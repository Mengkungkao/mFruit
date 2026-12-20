// A spring, described the way people think about it: how long one swing
// takes (response, in seconds) and how quickly it settles (dampingRatio: 1 is
// no overshoot, lower bounces). spring and damping are the matching values
// for Qt's SpringAnimation; Spring.qml sets them.
//
// SpringAnimation moves in steps of 16 ms: each step it adds spring * (target
// - value) to the velocity, takes damping * velocity off it, then moves by
// velocity * 0.016. The two values below make those steps land exactly on the
// curve of a real spring with this response and damping ratio: the step
// matrix gets the same eigenvalues as the spring has over 16 ms.
import QtQuick

QtObject {
    required property string name
    required property real response
    required property real dampingRatio
    // Reduce Motion. Then the spring lands on the target in its first step,
    // 16 ms, and stays: spring 1/0.016 moves the whole distance in one step,
    // and damping 1 takes all the velocity off in the next. (A spring of 0
    // would not do: SpringAnimation then stops where it is.)
    required property bool reduced

    readonly property real _step: 0.016
    readonly property real _omega: 2 * Math.PI / response
    readonly property real _decay: Math.exp(-dampingRatio * _omega * _step)
    readonly property real _trace: dampingRatio < 1
        ? 2 * _decay * Math.cos(_omega * Math.sqrt(1 - dampingRatio * dampingRatio) * _step)
        : 2 * _decay * Math.cosh(_omega * Math.sqrt(dampingRatio * dampingRatio - 1) * _step)

    readonly property real naturalDamping: 1 - _decay * _decay
    readonly property real naturalSpring: (2 - naturalDamping - _trace) / _step
    readonly property real spring: reduced ? 1 / _step : naturalSpring
    readonly property real damping: reduced ? 1 : naturalDamping

    // How far past the target it swings, as a fraction of the distance.
    readonly property real overshoot: dampingRatio < 1
        ? Math.exp(-dampingRatio * Math.PI / Math.sqrt(1 - dampingRatio * dampingRatio))
        : 0
}
