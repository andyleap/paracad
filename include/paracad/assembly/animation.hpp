#pragma once

#include <paracad/assembly/schema.hpp>
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace paracad::assembly {

/// AnimationState holds the current values of all stage variables
struct AnimationState {
    std::map<std::string, double> values;

    /// Get a value with default if not found
    double get(const std::string& name, double defaultValue = 0.0) const {
        auto it = values.find(name);
        return it != values.end() ? it->second : defaultValue;
    }
};

/// Easing functions for smooth interpolation
namespace easing {

/// Linear interpolation (no easing)
inline double linear(double t) {
    return t;
}

/// Ease-in (slow start, fast end) - quadratic
inline double easeIn(double t) {
    return t * t;
}

/// Ease-out (fast start, slow end) - quadratic
inline double easeOut(double t) {
    return t * (2 - t);
}

/// Ease-in-out (slow start and end) - quadratic
inline double easeInOut(double t) {
    return t < 0.5 ? 2 * t * t : -1 + (4 - 2 * t) * t;
}

/// Ease-in cubic
inline double easeInCubic(double t) {
    return t * t * t;
}

/// Ease-out cubic
inline double easeOutCubic(double t) {
    double f = t - 1;
    return f * f * f + 1;
}

/// Ease-in-out cubic
inline double easeInOutCubic(double t) {
    return t < 0.5 ? 4 * t * t * t : (t - 1) * (2 * t - 2) * (2 * t - 2) + 1;
}

/// Elastic ease-out (bouncy)
inline double easeOutElastic(double t) {
    if (t == 0 || t == 1) return t;
    double p = 0.3;
    double s = p / 4;
    return std::pow(2, -10 * t) * std::sin((t - s) * (2 * M_PI) / p) + 1;
}

/// Apply easing by name
inline double apply(const std::string& name, double t) {
    t = std::clamp(t, 0.0, 1.0);

    if (name == "ease-in" || name == "easeIn") return easeIn(t);
    if (name == "ease-out" || name == "easeOut") return easeOut(t);
    if (name == "ease-in-out" || name == "easeInOut") return easeInOut(t);
    if (name == "ease-in-cubic" || name == "easeInCubic") return easeInCubic(t);
    if (name == "ease-out-cubic" || name == "easeOutCubic") return easeOutCubic(t);
    if (name == "ease-in-out-cubic" || name == "easeInOutCubic") return easeInOutCubic(t);
    if (name == "elastic" || name == "easeOutElastic") return easeOutElastic(t);

    // Default to linear
    return linear(t);
}

} // namespace easing

/// AnimationEvaluator evaluates a timeline at a given time
class AnimationEvaluator {
public:
    /// Evaluate a timeline at the given time
    /// Returns an AnimationState with all stage values interpolated
    /// @param timeline The timeline to evaluate
    /// @param time The time to evaluate at
    /// @param loop If true, loop the time using fmod. If false, clamp to duration.
    static AnimationState evaluate(const Timeline& timeline, double time, bool loop = false) {
        AnimationState state;

        // Handle looping
        double effectiveTime = time;
        if (loop && timeline.duration > 0) {
            effectiveTime = std::fmod(time, timeline.duration);
            if (effectiveTime < 0) effectiveTime += timeline.duration;
        } else {
            effectiveTime = std::clamp(time, 0.0, timeline.duration);
        }

        // Evaluate each stage
        for (const auto& stage : timeline.stages) {
            // Check if this stage is active at the current time
            if (effectiveTime >= stage.startTime && effectiveTime <= stage.endTime) {
                // Calculate normalized time within stage
                double stageDuration = stage.endTime - stage.startTime;
                double normalizedTime = stageDuration > 0
                    ? (effectiveTime - stage.startTime) / stageDuration
                    : 0.0;

                // Apply easing
                double easedTime = easing::apply(stage.easing, normalizedTime);

                // Interpolate value
                double value = stage.fromValue + (stage.toValue - stage.fromValue) * easedTime;
                state.values[stage.name] = value;
            }
            // Check if we're before this stage starts
            else if (effectiveTime < stage.startTime) {
                // Use fromValue if this is the first stage for this variable
                if (state.values.find(stage.name) == state.values.end()) {
                    state.values[stage.name] = stage.fromValue;
                }
            }
            // We're after this stage ends
            else {
                // Use toValue (might be overwritten by later stages)
                state.values[stage.name] = stage.toValue;
            }
        }

        return state;
    }

    /// Get the total duration of a timeline
    static double getDuration(const Timeline& timeline) {
        return timeline.duration;
    }
};

/// AnimationController manages playback state for a timeline
class AnimationController {
public:
    AnimationController() = default;

    /// Set the timeline to animate
    void setTimeline(const Timeline* timeline) {
        m_timeline = timeline;
        m_currentTime = 0.0;
        m_playing = false;
        m_reverse = false;
    }

    /// Set whether the animation should loop
    void setLoop(bool loop) { m_loop = loop; }

    /// Check if looping is enabled
    bool isLooping() const { return m_loop; }

    /// Set whether the animation should boomerang (play forward then reverse)
    void setBoomerang(bool boomerang) { m_boomerang = boomerang; }

    /// Check if boomerang is enabled
    bool isBoomerang() const { return m_boomerang; }

    /// Start playback
    void play() { m_playing = true; }

    /// Pause playback
    void pause() { m_playing = false; }

    /// Stop playback and reset to start
    void stop() {
        m_playing = false;
        m_currentTime = 0.0;
        m_reverse = false;
    }

    /// Toggle play/pause
    void togglePlay() {
        m_playing = !m_playing;
    }

    /// Update the animation (call once per frame)
    /// @param deltaTime Time elapsed since last frame in seconds
    void update(double deltaTime) {
        if (!m_playing || !m_timeline) return;

        double delta = deltaTime * m_timeline->playbackRate;
        if (m_reverse) {
            m_currentTime -= delta;
        } else {
            m_currentTime += delta;
        }

        // Handle boomerang mode (ping-pong)
        if (m_boomerang) {
            if (!m_reverse && m_currentTime >= m_timeline->duration) {
                // Hit the end going forward, reverse direction
                m_currentTime = m_timeline->duration;
                m_reverse = true;
            } else if (m_reverse && m_currentTime <= 0) {
                // Hit the start going backward
                m_currentTime = 0.0;
                if (m_loop) {
                    // Start forward again
                    m_reverse = false;
                } else {
                    // Stop at start
                    m_playing = false;
                }
            }
        }
        // Handle regular looping (no boomerang)
        else if (m_loop) {
            if (m_currentTime > m_timeline->duration) {
                m_currentTime = std::fmod(m_currentTime, m_timeline->duration);
            }
        } else {
            // No loop, no boomerang - stop at end
            if (m_currentTime >= m_timeline->duration) {
                m_currentTime = m_timeline->duration;
                m_playing = false;
            }
        }
    }

    /// Get current animation state
    AnimationState getState() const {
        if (!m_timeline) return AnimationState{};
        // Never apply fmod looping in evaluator - we handle all time control here
        return AnimationEvaluator::evaluate(*m_timeline, m_currentTime, false);
    }

    /// Get current time
    double getCurrentTime() const { return m_currentTime; }

    /// Set current time (for scrubbing)
    void setCurrentTime(double time) { m_currentTime = time; }

    /// Check if playing
    bool isPlaying() const { return m_playing; }

    /// Check if currently playing in reverse (for boomerang)
    bool isReversing() const { return m_reverse; }

    /// Get timeline duration
    double getDuration() const {
        return m_timeline ? m_timeline->duration : 0.0;
    }

    /// Get progress as 0-1
    double getProgress() const {
        if (!m_timeline || m_timeline->duration <= 0) return 0.0;
        return m_currentTime / m_timeline->duration;
    }

private:
    const Timeline* m_timeline = nullptr;
    double m_currentTime = 0.0;
    bool m_playing = false;
    bool m_loop = false;
    bool m_boomerang = false;
    bool m_reverse = false;  // Current direction for boomerang mode
};

} // namespace paracad::assembly
