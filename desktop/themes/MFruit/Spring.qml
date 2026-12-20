// A SpringAnimation set from a spring preset. Use it in a Behavior:
//
//     Behavior on x { Spring { preset: Theme.motion.snappy } }
//
// With Reduce Motion on it lands on the target in one frame. It stops when
// it is within epsilon of the target and moving slower than that: 0.25 here,
// which suits pixels. For opacity or scale, set epsilon to 0.001.
import QtQuick

SpringAnimation {
    property SpringPreset preset: Theme.motion.smooth

    spring: preset.spring
    damping: preset.damping
    epsilon: 0.25
}
