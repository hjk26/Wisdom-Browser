import QtQuick
// Attach inside any item: WTooltip { text: "Back"; target: mouseArea } . Appears after 450 ms hover.
Item {
  id: t
  property string text; property var target   // a MouseArea
  property bool show: target && target.containsMouse
  parent: target ? target.parent : null
  z: 1000; visible: op.opacity > 0.01
  Timer { id: tm; interval: 450; running: t.show; onTriggered: op.shown = true }
  onShowChanged: if (!show) op.shown = false
  Rectangle { id: op; property bool shown: false
    x: (t.parent ? t.parent.width : 0) / 2 - width / 2; y: (t.parent ? t.parent.height : 0) + 6
    width: lbl.width + 16; height: 22; radius: 7; color: Theme.dark ? "#3a3a3f" : "#232326"
    opacity: shown ? 1 : 0; scale: shown ? 1 : 0.94; Behavior on opacity { NumberAnimation { duration: 110 } }
    Behavior on scale { NumberAnimation { duration: 110; easing.type: Easing.OutQuad } }
    Text { id: lbl; anchors.centerIn: parent; text: t.text; color: "white"; font.pixelSize: 11; font.family: Theme.family } }
}
