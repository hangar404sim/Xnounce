/// @file
/// The Virtual Purser: decides when each announcement plays
/// (docs/VP_SPEC.md § 4).
///
/// The purser reads one `SimState` per tick and drives a `PurserOutput`. It
/// never touches X-Plane or the audio system directly, so tests and
/// `xn_replay` can run full flights through it with a fake player. The
/// implementation is split by flight stage across boarding.cpp,
/// departure.cpp, signals.cpp, flight.cpp, arrival.cpp, queue.cpp, and
/// labels.cpp.
#pragma once

#include <algorithm>
#include <deque>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "core/aircraft_type.h"
#include "core/announcement.h"
#include "core/purser/payload_watch.h"
#include "core/settings.h"
#include "core/sim_state.h"
#include "core/simbrief.h"

namespace xn {

/// Boarding lifecycle stage (docs/VP_SPEC.md § 4.1a-c).
enum class BoardingStage {
  Idle,
  Loading,  ///< Passengers, fuel, or cargo are still loading.
  /// Everyone is aboard; holding until the ETD doors-close time
  /// (docs/VP_SPEC.md § 4.1b).
  Waiting,
  Complete
};

/// Estimated loading durations in seconds: `total` is the longest of `pax`,
/// `refuel`, and `cargo`, floored at `Settings::boardingMinS`
/// (docs/VP_SPEC.md § 4.1b).
struct LoadingEstimate {
  double pax = 0, refuel = 0, cargo = 0, total = 0;
};
/// Computes the loading estimate in seconds (docs/VP_SPEC.md § 4.1b).
/// `jitter` (typically 1 +/- 15%) scales only the passenger component.
LoadingEstimate estimateLoading(int pax, double typeFactor, double jitter,
                                double fuelToLoadKg, double cargoKg,
                                const Settings& set);

/// Audio sink driven by `Purser`. Implemented by `Player` in the plugin and
/// `replay::StoryPlayer` in tests and `xn_replay`.
class PurserOutput {
 public:
  virtual ~PurserOutput() = default;
  /// Starts an announcement and returns the chosen file label, or `nullopt`
  /// when the pack has no eligible file (the announcement is then skipped).
  virtual std::optional<std::string> play(AnnType type, CallContext ctx,
                                          bool interphone) = 0;
  virtual bool playing() const = 0;
  virtual void stop() = 0;
  /// Sounds the cockpit interphone call buzzer or chime (docs/VP_SPEC.md
  /// § 4.3).
  virtual void chime() = 0;
  /// Toggles boarding music; the player pauses it under announcements itself.
  virtual void setMusic(bool on) = 0;
  /// True while the player still has music active. The player can drop music
  /// on its own (e.g. sound-bank reload or pack rescan), prompting the purser
  /// to re-enable it.
  virtual bool musicOn() const = 0;
  /// Returns the delivery mode of the file that would play, or `nullopt` when
  /// none is eligible. `Mode::Interphone` routes through the cabin call.
  virtual std::optional<Mode> peek(AnnType type, CallContext ctx) const = 0;
};

/// Disposition of an announcement on the timeline.
enum class Outcome {
  Queued,
  Playing,
  Played,
  Skipped,
  NoSound,
  Expired,
  Disabled,
  Stopped,
  Unanswered,
  /// Dropped after AC power is lost for 3 s; treated as completed and not
  /// repeated (docs/VP_SPEC.md § 4.6, D-13).
  PowerLost
};
const char* outcomeName(Outcome o);

/// Record of one announcement event on the timeline and flight trace.
struct TimelineRow {
  double t = 0;  ///< Purser clock in seconds.
  AnnType type = AnnType::BoardingWelcome;
  CallContext context = CallContext::Any;
  Outcome outcome = Outcome::Queued;
  std::string detail;    ///< Chosen file label, or reason it did not play.
  double zuluSec = -1;   ///< UTC seconds since midnight, or -1 when unknown.
  double localSec = -1;  ///< Local seconds since midnight, or -1 when unknown.
};

/// Entry in the "coming up" list: either an announcement (`type` set) or a
/// milestone (`type` empty, text in `what`, e.g. "Start boarding by 12:39Z").
struct PendingItem {
  std::optional<AnnType> type;
  CallContext context = CallContext::Any;
  std::string what;
  std::string note;
  double inSec = -1;  ///< Seconds until due, or -1 when waiting on `condition`.
  std::string condition;
};

/// Flight-progress snapshot published for aircraft cabin actions
/// (docs/VP_SPEC.md § 4.7); the purser never reads it back. Each flag latches
/// when its stage is reached or its announcement is queued.
struct CabinStage {
  bool boarding = false;
  bool boardingComplete = false;
  bool doorsArmed = false;
  bool securedForTakeoff = false;
  bool seatedForTakeoff = false;
  bool takeoff = false;
  bool afterTakeoff = false;
  /// Purser clock (s) when CabinService was queued, or -1 if skipped/pending.
  double cabinServiceAt = -1;
  bool descentStarted = false;
  bool securedForLanding = false;
  bool seatedForLanding = false;
  bool touchdown = false;
  bool afterLanding = false;
  bool doorsDisarmed = false;
  double disarmedAt = -1;  ///< Purser clock (s) when DisarmDoors queued, or -1.
  bool deboarding = false;
  bool deboardingComplete = false;
  bool flightComplete = false;
};

/// Virtual Purser state machine for one aircraft. Main thread only.
class Purser {
 public:
  /// `out` must outlive this `Purser`. Pass a fixed `seed` for deterministic
  /// test timings.
  explicit Purser(PurserOutput& out, unsigned seed = std::random_device{}());

  /// Sets the active aircraft's type factor, interphone capability, and
  /// cockpit wording. Call before `tick()`.
  void setAircraft(const AircraftType& t) { type_ = t; }
  /// Updates boarding inputs from the SimBrief plan (docs/VP_SPEC.md § 4.1a-b).
  /// When `p.valid` is false, doors close as soon as loading completes.
  void setBoardingPlan(const BoardingPlan& p) { plan_ = p; }
  /// Advances one tick; `s.t` is the purser clock, which freezes while paused.
  void tick(const SimState& s, const Settings& set);

  /// Resets flight state. Subsequent ticks wait for X-Plane to settle and
  /// re-infer flight progress for mid-flight starts or teleports
  /// (docs/VP_SPEC.md § 4.4).
  void reset();
  void skip();
  /// Accelerates the earliest pending timer to now, or triggers the next
  /// condition-gated event (applied on the next `tick()`).
  void advance();
  /// Records a cockpit cabin call button press (docs/VP_SPEC.md § 4.3a).
  /// Depending on flight stage, hurries/completes boarding, calls Turbulence,
  /// or expedites the landing cabin check; never starts boarding. Applied on
  /// the next `tick()` with every press counted.
  void cabinCall() { ++callPresses_; }

  /// True once the Airline Pack is locked (from ArmDoors until the next flight;
  /// docs/VP_SPEC.md § 1.4).
  bool packLocked() const { return f_.armDoors; }
  /// True after takeoff thrust or lift-off; from here on the flight's OFP is
  /// latched (docs/VP_SPEC.md § 4.2a).
  bool tookOff() const { return f_.takeoff || f_.flown; }
  /// True after DeboardingComplete when turnaround is disabled
  /// (docs/VP_SPEC.md § 4.4).
  bool flightComplete() const { return f_.flightComplete; }
  CabinStage cabinStage() const;
  Phase phase() const { return phase_; }
  /// True when flight phase is estimated due to an absent or uninitialized FMS
  /// (docs/VP_SPEC.md (D-20)).
  bool phaseEstimated() const { return estimating_; }
  /// Human-readable flight stage for the Status tab (e.g. "Boarding",
  /// "Cruise").
  std::string stageLabel() const;
  /// First entry of `pendingLabels()`, or "-" when nothing is pending.
  std::string nextLabel() const;
  /// Active announcement (playing or ringing) in Fenix names, or "-" when idle.
  std::string nowLabel() const;
  /// Active announcement (playing or ringing on interphone), if any.
  std::optional<std::pair<AnnType, CallContext>> current() const {
    if (!current_) return std::nullopt;
    return std::make_pair(current_->type, current_->ctx);
  }
  /// 1-based attempt number of the active interphone call.
  int callAttempt() const { return call_.attempt + 1; }
  /// Session timeline entries, oldest first (bounded history).
  const std::deque<TimelineRow>& timeline() const { return timeline_; }
  /// True while the cabin is ringing the cockpit and waiting for an answer.
  /// False on aircraft whose interphone plays automatically without an answer
  /// (docs/VP_SPEC.md (D-33)).
  bool calling() const {
    return call_.active && !call_.talking && call_.answerAt < 0;
  }
  /// Next queued announcement, exposed so the audio player can prefetch it.
  std::optional<std::pair<AnnType, CallContext>> nextQueued() const {
    if (queue_.empty()) return std::nullopt;
    return std::make_pair(queue_.front().type, queue_.front().ctx);
  }
  /// Upcoming events, sorted with timed entries before condition-gated ones.
  std::vector<PendingItem> pending() const;
  /// Formatted text version of `pending()` using Fenix names (for logs/tests).
  std::vector<std::string> pendingLabels() const;
  /// Status warning shown before/during boarding (e.g. clock mismatch or hot
  /// start with engines running).
  const std::string& boardingNote() const { return boardingNote_; }
  /// Scheduled doors-close time (`BoardingComplete`) on the purser clock
  /// (docs/VP_SPEC.md § 4.1b), or -1 when not actively boarding. While
  /// following the aircraft's turnaround service, returns a large sentinel
  /// (`>= 1e12`).
  double boardingEndsAt() const {
    return f_.boarding && !f_.boardingComplete ? f_.closeAt : -1;
  }
  BoardingStage boardingStage() const;
  /// Seconds by which the loading estimate exceeds
  /// `ETD - Settings::endBeforeEtdS` when boarding is running late, else 0
  /// (docs/VP_SPEC.md § 4.1b).
  double boardingDelay() const;
  /// Loading estimate for the current boarding (zero-initialized before
  /// boarding).
  const LoadingEstimate& loadingEstimate() const { return f_.est; }
  /// Pre-boarding deadline (UTC seconds of day) by which boarding should start
  /// for on-time doors close under a usable plan, else -1
  /// (docs/VP_SPEC.md § 4.1a).
  double startBySec(const Settings& set) const;
  /// True once boarding has started on this flight (remains true after
  /// completion).
  bool boardingBegun() const { return f_.boarding; }
  /// Purser clock (s) when boarding started, or -1 when not actively boarding.
  double boardingStartedAt() const {
    return f_.boarding && !f_.boardingComplete ? f_.boardingStartAt : -1;
  }
  /// Callback for every added or updated timeline row (used by flight trace).
  void setEventSink(std::function<void(const TimelineRow&)> sink) {
    sink_ = std::move(sink);
  }
  /// Callback for non-announcement purser decisions (boarding start, takeoff
  /// cue, touchdown, phase estimation) with purser timestamp.
  void setNoteSink(std::function<void(double, const std::string&)> sink) {
    noteSink_ = std::move(sink);
  }

 private:
  struct Item {
    AnnType type;
    CallContext ctx = CallContext::Any;
    int expire = 0;  // Bitmask of Expire* flags below.
    double notBefore = 0;
  };
  enum : int {
    ExpireAtTakeoff = 1,
    ExpireLandingWindow = 2,
    ExpireAirborne = 4,
    ExpireOnGround = 8
  };
  struct Flags {
    bool inferred = false;
    // Purser clock (s) when post-load settling began (docs/VP_SPEC.md § 4.4).
    double settleFrom = -1;
    // Started parked with engines running: skip boarding until engines shut
    // down at the gate.
    bool hotStart = false;
    // Gate to takeoff.
    double armWaitSince = -1;
    bool boarding = false, boardingComplete = false, armDoors = false,
         armDoorsFinished = false;
    // Boarding timestamps on the purser clock (docs/VP_SPEC.md § 4.1a-b):
    // loadedAt/closeAt use kNever while following a turnaround service; etdAt
    // is -1 without a usable plan.
    std::string trigger;
    LoadingEstimate est;
    double boardingStartAt = -1, loadedAt = -1, closeAt = -1, etdAt = -1;
    int boardingPlanSeqno = -1;
    // Loading finished early; holding until the ETD doors-close time.
    bool waiting = false;
    // DepartureDelayed was queued or found absent in pack
    // (docs/VP_SPEC.md (D-35)).
    bool delayCalled = false;
    // Non-empty when Advance or cabin calls force immediate BoardingComplete;
    // holds the logged reason.
    std::string forceWhy;
    // Pre-boarding music active while cabin is prepared
    // (docs/VP_SPEC.md (D-36)).
    bool preMusic = false;
    // End timestamp of the last single NO SMOKING flick, for double-flick
    // detection.
    double lastFlickAt = -1;
    double armDoorsAt = -1, nextWelcome = -1;
    bool safetyQueued = false, safetyFinished = false;
    // First ground movement after boarding and randomized delay before
    // briefing (docs/VP_SPEC.md (D-22)).
    double movedAt = -1, safetyAfterMove = 30;
    bool taxied = false;
    double takeoffCheckDone = -1;
    // Takeoff cabin check and line-up gate (docs/VP_SPEC.md (D-23)).
    bool takeoffSecuredQueued = false, lineup = false;
    bool takeoffCallsQueued = false;
    bool takeoff = false, flown = false;
    double airborneSince = -1;
    // In flight.
    double afterTakeoffDue = -1;
    bool afterTakeoff = false, climbEntered = false;
    double cabinServiceDue = -1;
    bool cruiseEntered = false, cabinService = false;
    // Purser clock (s) when CabinService queued, or -1 if skipped or pending.
    double cabinServiceAt = -1;
    double descentDue = -1, descentAt = -1;
    bool descentEntered = false, descentStarted = false,
         descentFinished = false;
    double landingCheckDone = -1;
    // Landing cabin check and seats-for-landing gate (docs/VP_SPEC.md (D-24)).
    bool landingSecuredQueued = false, seatsLanding = false;
    bool landingCallsQueued = false;
    bool decompression = false;
    // Touchdown to flight end.
    double touchdownAt = -1;
    bool afterLanding = false, disarm = false;
    double disarmAt = -1, deboardAt = -1, deboardDone = -1;
    bool deboarding = false, deboardComplete = false;
    // True while boarding or deboarding follows the aircraft's turnaround
    // service (docs/VP_SPEC.md § 4.1c, D-29).
    bool boardingFollowed = false, deboardFollowed = false;
    // With turnaround off, a new OFP seqno starts the next flight
    // (docs/VP_SPEC.md (D-26)).
    bool flightComplete = false;
    int flightSeqno = -1;
    // Seatbelt sign debounce state.
    bool beltState = false;
    double beltChangedAt = -1;
    bool beltPending = false;
    bool slidesWere = false;
    bool forceLandingCalls = false;
    bool expediteTakeoffCheck = false, expediteLandingCheck = false;
    // ETD exceeds Settings::maxWaitMin from X-Plane's clock; plan does not
    // time doors (docs/VP_SPEC.md § 4.1a).
    bool clockMismatch = false;
    // NO SMOKING flick detector state (docs/VP_SPEC.md § 4.2).
    int nsLast = -1;
    double nsOffAt = -1;
    // Fallback flight-phase estimation state (docs/VP_SPEC.md (D-20)).
    bool fmsLeftPreflight = false;
    bool takeoffPowerSeen = false;
    double liftoffAt = -1;
    bool estimateLogged = false;
    double levelSince = -1;
  };

  struct Call {
    bool active = false;
    Item item{};
    int attempt = 0;
    double nextChime = 0;
    bool talking = false;
    bool forceAnswer = false;
    // Purser clock (s) to auto-play without an answer (docs/VP_SPEC.md (D-33)),
    // or -1 when waiting for the cockpit to answer.
    double answerAt = -1;
  };

  Phase estimatePhase(const SimState& s);
  bool estimateWanted(const SimState& s, const Settings& set) const;
  void infer(const SimState& s);
  void departure(const SimState& s, const Settings& set);
  void flight(const SimState& s, const Settings& set);
  void arrival(const SimState& s, const Settings& set);
  void runQueue(const SimState& s, const Settings& set);
  void runCall(const SimState& s, const Settings& set);
  void enqueue(AnnType t, CallContext c = CallContext::Any, int expire = 0,
               double notBefore = 0);
  void dropWhere(int expireMask, Outcome why);
  bool expired(const Item& it, const SimState& s, const Settings& set) const;
  void log(double t, AnnType type, CallContext c, Outcome o,
           std::string detail = {});
  void finishCurrent(Outcome o, std::string detail = {});
  void onFinished(const Item& it);
  void applyAdvance(const SimState& s, const Settings& set);
  void updateMusic(const SimState& s, const Settings& set);
  void boardingTriggers(const SimState& s, const Settings& set, bool atGate);
  void startBoarding(const SimState& s, const Settings& set,
                     const std::string& why);
  // Starts boarding driven by the aircraft's turnaround service
  // (docs/VP_SPEC.md § 4.1c, D-29).
  void startFollowedBoarding(const SimState& s, const Settings& set);
  void boardingProgress(const SimState& s, const Settings& set);
  // Maps the plan ETD onto the purser clock, or returns -1 when unusable;
  // updates clockMismatch and boardingNote_.
  double etdOnClock(const SimState& s, const Settings& set);
  double closeTime(const Settings& set) const;
  double fuelToLoad(const SimState& s) const;
  double cargoToLoad(const SimState& s) const;
  // Detects X-Plane Zulu-clock jumps during boarding to re-evaluate ETD
  // (docs/VP_SPEC.md § 4.1a).
  void watchClock(const SimState& s, const Settings& set);
  void onCabinCall(const SimState& s, const Settings& set);
  void callTurbulence(const SimState& s, const Settings& set);
  void onFlick(const SimState& s, const Settings& set);
  void signalTopOfDescent(const SimState& s);
  // Returns true on the tick a NO SMOKING flick completes (lit -> unlit -> lit
  // within Settings::nsFlickMaxS).
  bool detectFlick(const SimState& s, const Settings& set);
  void signalLineup(const SimState& s, const Settings& set,
                    const std::string& why);
  void signalSeatsLanding(const SimState& s, const Settings& set,
                          const std::string& why);
  void signalAfterTakeoff(const SimState& s, const std::string& why);
  // Earliest time the safety briefing may start (docs/VP_SPEC.md (D-22)).
  double safetyDue() const {
    return std::max(f_.movedAt + f_.safetyAfterMove,
                    f_.armDoorsAt + preSafetyDelay_);
  }
  // Resets flight flags for a new leg at the gate (turnaround, new OFP, or
  // post-hot-start engine shutdown) while preserving session state.
  void freshFlight(const SimState& s);
  double checkDuration(int pax, const Settings& set);
  double randIn(double lo, double hi);
  bool dark(const SimState& s, const Settings& set) const {
    return s.sunPitchDeg < set.darkSunDeg;
  }

  PurserOutput& out_;
  std::mt19937 rng_;
  AircraftType type_;
  const CockpitTerms& terms() const { return type_.terms; }
  Flags f_;
  Phase phase_ = Phase::PreFlight;
  Phase prevPhase_ = Phase::PreFlight;
  std::deque<Item> queue_;
  std::optional<Item> current_;
  double gapUntil_ = 0;
  double now_ = 0;
  Call call_;
  bool skipRequested_ = false, advanceRequested_ = false;
  // Cabin call presses queued since last tick and recent timestamps for the
  // triple-call shortcut (docs/VP_SPEC.md § 4.3a).
  int callPresses_ = 0;
  std::deque<double> callTimes_;
  // Purser clock (s) of the last Turbulence call; initialized far in the past
  // so cooldown is immediately satisfied.
  double turbulenceAt_ = -1e9;
  // Payload trigger watcher and per-tick trigger latches
  // (docs/VP_SPEC.md § 4.1a).
  PayloadWatch payload_;
  bool payloadChanged_ = false, doubleFlick_ = false;
  // Cached from the last tick for const startBySec() queries.
  int lastPax_ = 0;
  double lastFuelKg_ = 0, lastCargoKg_ = -1;
  // Cached from the last tick for const UI query methods (boardingDelay,
  // pending); startBy_ is -1 when unavailable.
  double endBeforeEtd_ = 600, delayCallAfter_ = 600, startBy_ = -1;
  BoardingPlan plan_;
  bool estimating_ = false;
  double zulu_ = -1;
  double local_ = -1;
  double lastZulu_ = -1, lastZuluT_ = -1;
  std::string boardingNote_;
  // Cached from the last tick for const pending() queries.
  AircraftServices svc_;
  std::deque<TimelineRow> timeline_;
  std::function<void(const TimelineRow&)> sink_;
  std::function<void(double, const std::string&)> noteSink_;
  void note(double t, const std::string& text);
  bool music_ = false;
  // Purser clock (s) when AC power dropped, or -1 while powered; outages under
  // kPowerLossS count as bus transfers (docs/VP_SPEC.md § 4.6, D-13, D-31).
  double acLostAt_ = -1;
  float preSafetyDelay_ = 60;
  bool flick_ = false;
  // True while holding the queue for the aircraft's own PA
  // (docs/VP_SPEC.md § 4.7); transitions are logged once.
  bool aircraftPaHeld_ = false;
};

}  // namespace xn
