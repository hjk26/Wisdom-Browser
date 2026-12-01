pragma Singleton
import QtQuick
// Named motion from Search's `enum Motion`. SpringAnimation spring/damping approximate response/dampingFraction.
QtObject {
  readonly property int quick: 140          // easeOut hover/press feedback
  readonly property int fade: 140
  readonly property real giveScale: 0.97    // pressed "give"
  readonly property var settle: ({ spring: 8.0, damping: 0.86 })
  readonly property var glide:  ({ spring: 5.6, damping: 0.82 })
  readonly property var peek:   ({ spring: 8.0, damping: 0.92 })
}
