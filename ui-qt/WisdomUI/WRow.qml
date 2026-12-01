import QtQuick
// A sidebar/menu row: hover wash, selected weight, press "give", close affordance.
Item {
  id: r
  property string text; property string trailing; property bool selected: false; property bool closable: false
  property alias hovered: m.containsMouse
  signal clicked(); signal closed()
  width: parent ? parent.width : 200; height: Theme.rowH
  scale: m.pressed ? Motion.giveScale : 1
  Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
  Rectangle { anchors.fill: parent; radius: Theme.radius; color: Theme.wash
    opacity: r.selected ? 0 : (m.containsMouse ? Theme.hoverOp : 0)
    Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
  Rectangle { x: 10; anchors.verticalCenter: parent.verticalCenter; width: 16; height: 16; radius: 4; color: Theme.wash; opacity: .25; visible: !r.trailing }
  Text { x: r.trailing ? 10 : 34; anchors.verticalCenter: parent.verticalCenter; width: parent.width - (r.trailing ? 90 : 60)
    elide: Text.ElideRight; text: r.text; font.family: Theme.family; font.pixelSize: r.trailing ? 13 : 12
    font.weight: r.selected ? Font.DemiBold : Font.Medium; color: Theme.ink
    opacity: r.selected ? 0.95 : (m.containsMouse ? 0.88 : Theme.mutedOp + 0.05)
    Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
  Text { anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
    text: r.trailing ? r.trailing : "×"; font.pixelSize: r.trailing ? 11 : 15; color: Theme.ink
    opacity: r.trailing ? 0.4 : (m.containsMouse && r.closable ? 0.5 : 0); Behavior on opacity { NumberAnimation { duration: Motion.fade } } }
  MouseArea { id: m; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.MiddleButton
    onClicked: (e) => e.button === Qt.MiddleButton ? r.closed() : r.clicked() }
  MouseArea { visible: r.closable && !r.trailing; anchors.right: parent.right; width: 26; height: parent.height; hoverEnabled: true; onClicked: r.closed() }
}
