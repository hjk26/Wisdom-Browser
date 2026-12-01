import QtQuick
// The single selection pill that glides between rows.
Rectangle {
  property real targetY: 0
  height: Theme.rowH; radius: Theme.radius; color: Theme.wash; opacity: Theme.selectOp
  y: targetY
  Behavior on y { SpringAnimation { spring: Motion.glide.spring; damping: Motion.glide.damping * 0.55; epsilon: 0.25 } }
}
