import QtQuick
import QtQuick.Shapes

// The NSDR mark: a closed eye at the center of widening rings of attention,
// in the theme's accent. share/nsdr.svg is the same drawing for the launcher.
Item {
    id: root

    property real size: 40
    property color color: theme.accent
    property color eyeColor: theme.accentForeground

    implicitWidth: size
    implicitHeight: size

    Shape {
        width: 64
        height: 64
        scale: root.size / 64
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: "transparent"
            strokeColor: Qt.rgba(root.color.r, root.color.g, root.color.b, 0.3)
            strokeWidth: 2
            PathAngleArc { centerX: 32; centerY: 32; radiusX: 30; radiusY: 30; startAngle: 0; sweepAngle: 360 }
        }
        ShapePath {
            fillColor: "transparent"
            strokeColor: Qt.rgba(root.color.r, root.color.g, root.color.b, 0.6)
            strokeWidth: 2
            PathAngleArc { centerX: 32; centerY: 32; radiusX: 22.5; radiusY: 22.5; startAngle: 0; sweepAngle: 360 }
        }
        ShapePath {
            fillColor: root.color
            strokeWidth: -1
            PathAngleArc { centerX: 32; centerY: 32; radiusX: 15; radiusY: 15; startAngle: 0; sweepAngle: 360 }
        }
        // The closed eye and its lashes.
        ShapePath {
            fillColor: "transparent"
            strokeColor: root.eyeColor
            strokeWidth: 2.4
            capStyle: ShapePath.RoundCap
            PathSvg { path: "M23.5 30.5 Q32 38.5 40.5 30.5 M26.2 34 L24.6 37.2 M32 35.6 L32 39.4 M37.8 34 L39.4 37.2" }
        }
    }
}
