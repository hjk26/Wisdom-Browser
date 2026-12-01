pragma Singleton
import QtQuick
// Design tokens taken from Search's Design.swift (light/dark neutrals, sizes).
QtObject {
  property bool dark: false
  readonly property color ink:      dark ? Qt.rgba(.93,.93,.93,1) : Qt.rgba(.09,.09,.09,1)
  readonly property color ground:   dark ? Qt.rgba(.11,.11,.11,1) : "white"
  readonly property color hairline: dark ? Qt.rgba(.20,.20,.20,1) : Qt.rgba(.91,.91,.91,1)
  readonly property real  mutedOp: dark ? 0.58 : 0.55
  readonly property real  hoverOp: 0.045
  readonly property real  selectOp: 0.075
  readonly property color wash: dark ? "white" : "black"
  readonly property int rowH: 28
  readonly property int rowHRoomy: 36
  readonly property int radius: 9
  readonly property int cardRadius: 10
  readonly property int launcherRadius: 14
  readonly property int gap: 8
  readonly property int pinH: 40
  readonly property string family: "Inter"
  // Space tint: ~33% colour mixed with white (17% over dark base).
  function tint(c) { var k = Qt.color(c), w = dark ? 0.17 : 0.33, b = dark ? 0.125 : 1
    return Qt.rgba(k.r*w + b*(1-w), k.g*w + b*(1-w), k.b*w + b*(1-w), 1) }
}
