import QtQuick
// Square toolbar button: hover wash, press give, disabled dimming.
Item {
  id: b
  property string glyph; property bool enabledBtn: true
  signal clicked()
  width: 30; height: 28; opacity: enabledBtn ? 1 : 0.35
  scale: m.pressed ? Motion.giveScale : 1
  Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
  Rectangle { anchors.fill: parent; radius: Theme.radius; color: Theme.dark ? "white" : "black"; opacity: m.containsMouse && b.enabledBtn ? 0.09 : 0
    Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
  Text { anchors.centerIn: parent; text: b.glyph; font.pixelSize: 15; color: Theme.ink; opacity: 0.7 }
  MouseArea { id: m; anchors.fill: parent; hoverEnabled: true; onClicked: if (b.enabledBtn) b.clicked() }
}
