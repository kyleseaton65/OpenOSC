#include "openosc/acquisition/auto_setup.hpp"
#include "openosc/acquisition/timebases.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::scope {
// A few excursions can span many codes on the most sensitive range. Use the
// whole record's AC power, retaining a DC level relative to the calibrated zero.
bool AutoSetup::atNoiseFloor(const SignalSummary &s, const ChannelMetadata &channel) {
    constexpr double FloorCodes = 4;
    return channel.millivoltsPerDivision == VoltageRanges::millivolts(0) &&
           (channel.coupling == Coupling::Ac || std::abs(s.mean - channel.zeroCode) < FloorCodes) &&
           s.rms * s.rms - s.mean * s.mean < FloorCodes * FloorCodes;
}

bool AutoSetup::flat(const SignalSummary &s, const ChannelMetadata &channel) {
    return s.valid && ((s.maximum - s.minimum) * channel.voltsPerCode * 1000 < SlowFlatMillivolts ||
                       s.rms * s.rms - s.mean * s.mean < FlatCodes * FlatCodes);
}

void AutoSetup::begin(const ScopeRequest &request,unsigned channel,uint32_t now,uint8_t verticalDivisions,bool keepOffset) {
    original_=trial_=request;
    verticalDivisions_ = std::max<uint8_t>(2, verticalDivisions);
    keepOffset_ = keepOffset;
    minimumRange_[0] = minimumRange_[1] = 0;
    // The source: the trigger's own channel while it is enabled (the one the user triggers on, whatever
    // channel the keys select now), else the selected one, else the enabled one.
    const unsigned source=unsigned(request.trigger.channel);
    channel_=source<2 && request.frontend.enabled[source] ? source
           : channel<2 && request.frontend.enabled[channel] ? channel : request.frontend.enabled[0] ? 0 : 1;
    trial_.trigger.mode=TriggerMode::Auto;
    if (trial_.trigger.qualified()) trial_.trigger.edge=Edge::Rising; // Use the default slope when switching to edge triggering.
    trial_.trigger.type=TriggerType::Edge;
    trial_.trigger.channel=Channel(channel_); trial_.trigger.level=0;
    // Start independently of a previous20s/div or10ns/div window.
    // Trials keep the record budget: DataAccess captures them into its own trial area at a fixed
    // depth, so the record on show (and a HOLD to return to) stays untouched.
    trial_.timebaseNs=SurveyTimebaseNs;
    trial_.rollAuto=false;
    for (unsigned c=0;c<2;++c) if (trial_.frontend.enabled[c]) {
        trial_.frontend.range[c]=VoltageRanges::Count-1;
        if (!keepOffset_) trial_.frontend.position[c]=80;
    }
    state_=State::Searching; attempts_=0; hasSequence_=timing_=verified_=provisional_=counterRejected_=false;
    counterWait_=CounterWait::None;
    totalDeadline_=now+600000;
    begun_=now; slowSeen_=slowFound_=slowHold_=false;
    changed(now);
}
bool AutoSetup::changed(uint32_t now) {
    // Each finite trial gets its actual capture duration plus2s for settling,
    // snapshot copy and foreground work. The longest supported window is200s.
    deadline_=now+recordMs()+2000;
    appliedAt_=now; if (counterWait_==CounterWait::Waiting) counterWait_=CounterWait::None;
    if (++attempts_>64) { state_=State::Timeout; return false; }
    return true;
}
void AutoSetup::tick(uint32_t now) {
    if (active() && (int32_t(now-deadline_)>=0 || int32_t(now-totalDeadline_)>=0)) state_=State::Timeout;
}
void AutoSetup::complete() {
    trial_.rollAuto=original_.rollAuto;
    state_=State::Complete;
}
bool AutoSetup::observe(const FrameView &frame,uint32_t now,const CounterSnapshot *counters) {
    tick(now);
    if (!active() || !frame.valid() || (hasSequence_ && sequence_==frame.metadata().sequence)) return false;
    const auto &metadata=frame.metadata();
    if (metadata.timebaseNs && metadata.timebaseNs!=trial_.timebaseNs) return false;
    for (unsigned c=0;c<2;++c) if (trial_.frontend.enabled[c]) {
        if (!metadata.channels[c].calibrated) { state_=State::Uncalibrated; return false; }
        if (metadata.channels[c].millivoltsPerDivision!=VoltageRanges::millivolts(trial_.frontend.range[c]) ||
            metadata.channels[c].coupling!=trial_.frontend.coupling[c] ||
            metadata.channels[c].analogPosition!=trial_.frontend.position[c]) return false;
    }
    sequence_=metadata.sequence; hasSequence_=true;
    if (int32_t(now-begun_)>=int32_t(SlowWaitMs)) slowHold_=false; // No other level came: measure what is there.
    SignalSummary summaries[2]; uint8_t usable=0;
    const bool rangeChanged=vertical(frame,summaries,usable);
    const auto slow=active() ? slowSwitch(frame,summaries) : Slow::None;
    if (slow==Slow::Done) { complete(); return true; }
    if (slow==Slow::Wider) { timing_=false; return changed(now); }
    if (rangeChanged) { timing_=false; return changed(now); }
    if (!active()) return false;
    if (!usable) { if (waitSlow(now)) return false; state_=State::NoSignal; return false; } // Perhaps the off half of a slow switch.
    // The level and the edge bands come from the bulk of the codes: one spike must not lift the
    // middle above a square wave, while a train of narrow pulses stays the signal (SignalBands).
    SignalBand bands[2];
    SignalBands::measure(frame,bands);
    Periodicity periodic[2];
    for (unsigned c=0;c<2;++c) if ((usable&(1U<<c)) && bands[c].valid) {
        periodic[c]=periodicity(frame,Channel(c),bands[c]);
        if (jitter(summaries[c])) { periodic[c].coherent=false; periodic[c].hertz=0; } // A period by chance.
        periodic[c].noiseFloor = !periodic[c].coherent && atNoiseFloor(summaries[c], metadata.channels[c]);
    }
    // Prefer the trigger channel. Switch away from a flat trace or ADC noise floor
    // when the other channel has a signal, and prefer a periodic trace over noise.
    // Fewer than two edges can indicate a slow signal. Let timing() widen its window.
    const unsigned previousChannel=channel_;
    if (!(usable&(1U<<channel_))) channel_=usable&1 ? 0 : 1;
    const unsigned other=channel_^1;
    const auto noise=[&](unsigned c) { return !periodic[c].coherent && periodic[c].edges>=SlowEdges; };
    const auto floor=[&](unsigned c) { return periodic[c].noiseFloor && periodic[c].edges>=2; };
    if ((usable&(1U<<other)) &&
        !floor(other) &&
        ((periodic[other].coherent && noise(channel_)) ||
         floor(channel_) ||
         (summaries[channel_].maximum-summaries[channel_].minimum<4 && summaries[other].maximum-summaries[other].minimum>=4)))
        channel_=other;
    trial_.trigger.channel=Channel(channel_);
    const auto &band=bands[channel_];
    if (!band.valid) return false;
    const int16_t level=levelOf(band);
    const bool sourceChanged=channel_!=previousChannel;
    if (sourceChanged) { provisional_=counterRejected_=false; counterWait_=CounterWait::None; }
    if (!timing_ || sourceChanged) {
        timing_=true; verified_=false;
        if (trial_.trigger.level!=level || sourceChanged) { trial_.trigger.level=level; return changed(now); }
    }
    // One level on a settled range: perhaps half of a slow pulse train, so wait for the other one.
    periodic[channel_].flat=!periodic[channel_].coherent && flat(summaries[channel_],metadata.channels[channel_]);
    if (periodic[channel_].flat && waitSlow(now)) return false;
    return timing(band,periodic[channel_],metadata.samplesPerSecond.value(),now,counters);
}
AutoSetup::Periodicity AutoSetup::periodicity(const FrameView &frame,Channel channel,const SignalBand &band) {
    // Edges between 30 % and 70 % of the band; the period is the one most of them agree on.
    EdgeScanner edges;
    edges.begin(band.low,band.high,EdgeScanner::laneBurst(frame.metadata()));
    edges.scan(frame,channel);
    Periodicity result;
    result.edges=edges.edges();
    result.coherent=edges.votedFrequency(frame.metadata().samplesPerSecond.value(),result.hertz);
    if (!result.coherent) result.hertz=0;
    return result;
}
// The flat records of the source this search: their levels at the input. Two of them apart by a
// switch's step take the slow-switch setup (see SlowWaitMs).
AutoSetup::Slow AutoSetup::slowSwitch(const FrameView &frame, const SignalSummary (&summaries)[2]) {
    const unsigned c=channel_;
    const auto &s=summaries[c];
    if (!trial_.frontend.enabled[c] || !s.valid || s.minimum<=-125 || s.maximum>=125) return Slow::None;
    const auto &channel=frame.metadata().channels[c];
    const double millivoltsPerCode=channel.voltsPerCode*1000;
    if (!flat(s,channel)) return Slow::None; // An edge or a waveform.
    const double level=(s.mean-channel.zeroCode)*millivoltsPerCode;
    if (!slowSeen_) { slowLow_=slowHigh_=level; slowSeen_=true; return Slow::None; }
    slowLow_=std::min(slowLow_,level); slowHigh_=std::max(slowHigh_,level);
    if (slowHigh_-slowLow_<SlowStepMillivolts) return Slow::None;
    // Both levels within 3 divisions of the middle line, the offset bringing the middle to the centre.
    const double middle=(slowHigh_+slowLow_)/2, half=(slowHigh_-slowLow_)/2;
    unsigned range=minimumRange_[c];
    while (range+1<VoltageRanges::Count &&
           (half>3*double(VoltageRanges::millivolts(range)) || std::abs(middle)>4*double(VoltageRanges::millivolts(range)))) ++range;
    trial_.frontend.range[c]=range;
    trial_.frontend.position[c]=std::clamp<int>(int(std::lround(80+20*middle/VoltageRanges::millivolts(range))),0,160);
    trial_.trigger.channel=Channel(c);
    trial_.trigger.level=0; // The middle, now at the centre.
    slowFound_=true;
    if (trial_.timebaseNs>=SlowTimebaseNs) { trial_.timebaseNs=SlowTimebaseNs; return Slow::Done; }
    uint64_t next=SlowTimebaseNs; // Ten times this window, at most the rolling one.
    for (auto value:Timebases::Values) if (value>=trial_.timebaseNs*10) { next=std::min(value,SlowTimebaseNs); break; }
    trial_.timebaseNs=next;
    return Slow::Wider;
}
// A flat or empty source, early in the search: keep looking (the same trial) for a slow switch's
// other level.
bool AutoSetup::waitSlow(uint32_t now) {
    if (int32_t(now-begun_)>=int32_t(SlowWaitMs)) return false;
    deadline_=now+recordMs()+2000;
    return true;
}
int16_t AutoSetup::levelOf(const SignalBand &band) { return int16_t(std::clamp((int(band.low)+band.high)/2,-127,126)); }
} // namespace openosc::scope
