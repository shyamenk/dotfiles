import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

ApplicationWindow {
    id: win
    width: 1120
    height: 780
    minimumWidth: 860
    minimumHeight: 680
    visible: true
    title: "NSDR"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    // The words for each step of the protocol; Backend has their lengths.
    // `breath` marks the steps that ask for calming breaths, where the orb
    // says when to breathe in and out.
    readonly property var steps: [
        { title: qsTr("Get into position"), breath: false,
          body: qsTr("Sit or lie down somewhere comfortable and close your eyes. Most of what keeps your brain busy comes in through your eyes, so closing them lets it rest.") },
        { title: qsTr("The calming breath"), breath: true,
          body: qsTr("Breathe in deeply through your nose, then let all the air out slowly through lips pressed almost shut, as if through a straw. Four times, then breathe normally.") },
        { title: qsTr("A spotlight on your feet"), breath: false,
          body: qsTr("Picture yourself standing over your body with a flashlight pointed at your feet. Notice what the soles of your feet feel. Tingling or numbness are both fine.") },
        { title: qsTr("Light up your lower body"), breath: true,
          body: qsTr("Slowly widen the beam to your shins and calves, your thighs, and up to your waist. Take three calming breaths, and let your legs sink a centimeter on each breath out.") },
        { title: qsTr("Belly, chest, arms and back"), breath: true,
          body: qsTr("Let your belly rise as you breathe in and fall as you breathe out. Widen the beam to your chest, neck and arms. Feel where your back touches something, and sink on one calming breath.") },
        { title: qsTr("Soften your face"), breath: false,
          body: qsTr("Shine the beam on your face and head. Let your jaw, your forehead and the muscles around your eyes go soft. Make each breath out a little longer than the breath in.") },
        { title: qsTr("Light the whole body, then dim it"), breath: true,
          body: qsTr("Spread the beam from your head to your feet and look at your whole body in the light. Then turn it down. One last calming breath, and let everything sink.") },
        { title: qsTr("Wake up slowly"), breath: false,
          body: qsTr("Wiggle your toes, then move your ankles and knees, your upper body and head, your hands and arms. Lift your arms a little and set them down. Open your eyes when you're ready.") }
    ]
    readonly property var current: steps[backend.step]
    readonly property bool breathCue: backend.running && current.breath

    function tint(c, alpha) { return Qt.rgba(c.r, c.g, c.b, alpha) }
    function clock(seconds) {
        const s = Math.max(0, seconds)
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
    }

    // The orb breathes: four seconds in, six out. It keeps going before and
    // after a session, and holds still while one is paused.
    property real breath: 0
    property bool inhaling: true
    SequentialAnimation {
        id: breathing
        loops: Animation.Infinite
        running: true
        paused: backend.started && !backend.running
        ScriptAction { script: win.inhaling = true }
        NumberAnimation { target: win; property: "breath"; to: 1; duration: 4000; easing.type: Easing.InOutSine }
        ScriptAction { script: win.inhaling = false }
        NumberAnimation { target: win; property: "breath"; to: 0; duration: 6000; easing.type: Easing.InOutSine }
    }
    Connections {
        target: backend
        // Each step starts on a breath in.
        function onStepChanged() {
            win.breath = 0
            breathing.restart()
        }
    }

    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; onActivated: backend.toggle() }
    Shortcut { sequence: "Right"; onActivated: backend.next() }
    Shortcut { sequence: "N"; onActivated: backend.next() }
    Shortcut { sequence: "Left"; onActivated: backend.previous() }
    Shortcut { sequence: "P"; onActivated: backend.previous() }
    Shortcut { sequence: "R"; onActivated: backend.restart() }
    Shortcut { sequence: "M"; onActivated: sound.toggleEnabled() }
    Shortcut { sequence: "V"; onActivated: sound.toggleVoice() }
    Shortcut { sequence: "B"; onActivated: sound.toggleMusic() }
    Shortcut { sequence: "Up"; onActivated: sound.volume = Math.min(1, sound.volume + 0.1) }
    Shortcut { sequence: "Down"; onActivated: sound.volume = Math.max(0, sound.volume - 0.1) }

    // A round, flat button holding a glyph.
    component IconButton: AbstractButton {
        id: control
        property string glyph
        property real glyphSize: 22
        property bool primary: false
        implicitWidth: primary ? 72 : 48
        implicitHeight: implicitWidth
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        background: Rectangle {
            radius: width / 2
            color: control.primary ? theme.accent
                 : win.tint(theme.foreground, control.down ? 0.14 : control.hovered ? 0.08 : 0)
            scale: control.primary && control.hovered ? 1.04 : 1
            Behavior on scale { NumberAnimation { duration: 120 } }
            Behavior on color { ColorAnimation { duration: 120 } }
        }
        contentItem: Item {
            Glyph {
                anchors.centerIn: parent
                name: control.glyph
                size: control.glyphSize
                color: control.primary ? theme.accentForeground : theme.foreground
                opacity: control.enabled ? (control.primary ? 1 : 0.85) : 0.3
            }
        }
        ToolTip.visible: hovered && ToolTip.text.length > 0
        ToolTip.delay: 600
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // The sidebar: the mark, the steps, the sound.
            Rectangle {
                Layout.preferredWidth: 330
                Layout.fillHeight: true
                color: win.tint(theme.foreground, theme.light ? 0.035 : 0.03)

                Rectangle {
                    anchors.right: parent.right
                    width: 1
                    height: parent.height
                    color: win.tint(theme.foreground, 0.08)
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 0

                    RowLayout {
                        spacing: 14
                        Logo { size: 44 }
                        ColumnLayout {
                            spacing: 2
                            Label {
                                text: "NSDR"
                                font.pixelSize: 20
                                font.weight: Font.Bold
                                font.letterSpacing: 4
                            }
                            Label {
                                text: qsTr("Non-Sleep Deep Rest")
                                font.pixelSize: 12
                                opacity: 0.6
                            }
                        }
                    }

                    Label {
                        Layout.topMargin: 36
                        Layout.bottomMargin: 10
                        text: qsTr("Session").toUpperCase()
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.6
                        opacity: 0.5
                    }

                    Repeater {
                        model: win.steps.length
                        delegate: Item {
                            id: row
                            required property int index
                            readonly property bool done: backend.finished || (backend.started && index < backend.step)
                            readonly property bool active: backend.started && !backend.finished && index === backend.step
                            objectName: "step" + index
                            Layout.fillWidth: true
                            Layout.preferredHeight: 40

                            Rectangle {
                                anchors.fill: parent
                                radius: Math.min(6, theme.radius)
                                color: row.active ? win.tint(theme.accent, 0.14)
                                     : rowMouse.containsMouse ? win.tint(theme.foreground, 0.05) : "transparent"
                                Behavior on color { ColorAnimation { duration: 150 } }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 12
                                spacing: 12

                                Rectangle {
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                    radius: 12
                                    color: row.active ? theme.accent : row.done ? win.tint(theme.accent, 0.2) : "transparent"
                                    border.width: row.active || row.done ? 0 : 1
                                    border.color: win.tint(theme.foreground, 0.25)

                                    Label {
                                        anchors.centerIn: parent
                                        visible: !row.done
                                        text: (row.index + 1).toLocaleString(Qt.locale(), "f", 0)
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        color: row.active ? theme.accentForeground : theme.foreground
                                        opacity: row.active ? 1 : 0.6
                                    }
                                    Glyph {
                                        anchors.centerIn: parent
                                        visible: row.done
                                        name: "check"
                                        size: 15
                                        color: theme.accent
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: win.steps[row.index].title
                                    elide: Text.ElideRight
                                    font.pixelSize: 13
                                    font.weight: row.active ? Font.DemiBold : Font.Normal
                                    opacity: row.active || row.done ? 1 : 0.72
                                }

                                Label {
                                    text: win.clock(backend.stepDurations[row.index])
                                    font.pixelSize: 12
                                    font.features: { "tnum": 1 }
                                    opacity: 0.45
                                }
                            }

                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.jumpTo(row.index)
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // The soundscape: on or off, and how loud.
                    Label {
                        Layout.bottomMargin: 4
                        text: qsTr("Soundscape").toUpperCase()
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.6
                        opacity: 0.5
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        IconButton {
                            objectName: "soundButton"
                            glyph: sound.enabled ? "volume" : "mute"
                            glyphSize: 20
                            implicitWidth: 40
                            ToolTip.text: sound.enabled ? qsTr("Mute") : qsTr("Unmute")
                            onClicked: sound.toggleEnabled()
                        }
                        Slider {
                            Layout.fillWidth: true
                            from: 0
                            to: 1
                            value: sound.volume
                            enabled: sound.enabled
                            focusPolicy: Qt.NoFocus
                            onMoved: sound.volume = value
                        }
                    }
                    // What plays: the spoken guide and the music, each on or off.
                    Repeater {
                        model: [
                            { name: "voiceSwitch", label: qsTr("Voice guide"), on: sound.voiceEnabled, toggle: () => sound.toggleVoice() },
                            { name: "musicSwitch", label: qsTr("Background music"), on: sound.musicEnabled, toggle: () => sound.toggleMusic() }
                        ]
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 36
                            spacing: 8
                            Label {
                                Layout.fillWidth: true
                                Layout.leftMargin: 10
                                text: modelData.label
                                font.pixelSize: 13
                                opacity: sound.enabled ? 0.85 : 0.4
                            }
                            Switch {
                                objectName: modelData.name
                                checked: modelData.on
                                enabled: sound.enabled
                                focusPolicy: Qt.NoFocus
                                onToggled: modelData.toggle()
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: sound.error.length > 0
                        text: sound.error
                        wrapMode: Text.Wrap
                        font.pixelSize: 12
                        color: theme.colors.red || "#e06c75"
                    }
                }
            }

            // The session itself.
            Item {
                id: stage
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(620, stage.width - 80)
                    spacing: 0

                    // The orb inside a ring that fills as the session goes on.
                    Item {
                        id: dial
                        readonly property real size: Math.min(330, stage.height * 0.44, stage.width * 0.6)
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: size
                        Layout.preferredHeight: size

                        Repeater {
                            model: 3
                            delegate: Rectangle {
                                required property int index
                                anchors.centerIn: parent
                                readonly property real base: [0.82, 0.68, 0.54][index]
                                width: dial.size * (base + 0.08 * win.breath * (3 - index) / 3)
                                height: width
                                radius: width / 2
                                color: win.tint(theme.accent, [0.05, 0.08, 0.13][index])
                                border.width: index === 2 ? 1 : 0
                                border.color: win.tint(theme.accent, 0.35)
                            }
                        }

                        Shape {
                            anchors.fill: parent
                            preferredRendererType: Shape.CurveRenderer
                            ShapePath {
                                fillColor: "transparent"
                                strokeColor: win.tint(theme.foreground, 0.08)
                                strokeWidth: 3
                                PathAngleArc {
                                    centerX: dial.size / 2; centerY: dial.size / 2
                                    radiusX: dial.size / 2 - 3; radiusY: radiusX
                                    startAngle: -90; sweepAngle: 360
                                }
                            }
                            ShapePath {
                                fillColor: "transparent"
                                strokeColor: theme.accent
                                strokeWidth: 4
                                capStyle: ShapePath.RoundCap
                                PathAngleArc {
                                    centerX: dial.size / 2; centerY: dial.size / 2
                                    radiusX: dial.size / 2 - 3; radiusY: radiusX
                                    startAngle: -90
                                    sweepAngle: 360 * backend.progress
                                }
                            }
                        }

                        // A tick where each step begins.
                        Repeater {
                            model: win.steps.length
                            delegate: Rectangle {
                                required property int index
                                readonly property real angle: {
                                    let start = 0
                                    for (let i = 0; i < index; ++i)
                                        start += backend.stepDurations[i]
                                    return 2 * Math.PI * start / backend.total - Math.PI / 2
                                }
                                readonly property real r: dial.size / 2 - 3
                                width: 9
                                height: 9
                                radius: 4.5
                                x: dial.size / 2 + r * Math.cos(angle) - 4.5
                                y: dial.size / 2 + r * Math.sin(angle) - 4.5
                                color: backend.started && index <= backend.step ? theme.accent : win.tint(theme.foreground, 0.3)
                                border.width: 2
                                border.color: theme.background
                            }
                        }

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 2
                            Label {
                                objectName: "remaining"
                                Layout.alignment: Qt.AlignHCenter
                                text: backend.finished ? "0:00" : win.clock(backend.remaining)
                                font.pixelSize: Math.round(dial.size * 0.17)
                                font.weight: Font.Light
                                font.features: { "tnum": 1 }
                            }
                            Label {
                                objectName: "dialCaption"
                                Layout.alignment: Qt.AlignHCenter
                                text: win.breathCue ? (win.inhaling ? qsTr("Breathe in") : qsTr("Breathe out"))
                                    : backend.finished ? qsTr("Complete")
                                    : !backend.started ? qsTr("Ready")
                                    : backend.running ? qsTr("Remaining") : qsTr("Paused")
                                font.pixelSize: 13
                                font.letterSpacing: 1.2
                                color: win.breathCue || (backend.started && !backend.running && !backend.finished) ? theme.accent : theme.foreground
                                opacity: win.breathCue ? 1 : 0.6
                            }
                        }
                    }

                    Label {
                        objectName: "eyebrow"
                        Layout.topMargin: 36
                        Layout.alignment: Qt.AlignHCenter
                        text: (backend.finished ? qsTr("Session complete")
                              : !backend.started ? qsTr("10-minute protocol")
                              : qsTr("Step %1 of %2").arg(backend.step + 1).arg(win.steps.length)).toUpperCase()
                        color: theme.accent
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.letterSpacing: 2
                    }

                    Label {
                        objectName: "title"
                        Layout.topMargin: 10
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: backend.finished ? qsTr("You're back, and rested")
                            : !backend.started ? qsTr("Ten minutes of deep rest")
                            : win.current.title
                        font.pixelSize: 30
                        font.weight: Font.DemiBold
                    }

                    Label {
                        objectName: "body"
                        Layout.topMargin: 12
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(implicitHeight, 72)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        lineHeight: 1.35
                        text: backend.finished ? qsTr("You chose what your brain noticed by pointing the spotlight of your attention. Come back to this whenever you feel drained, day or night, or after a short night's sleep.")
                            : !backend.started ? qsTr("Lie down or sit comfortably. A calm voice reads each step aloud after a soft bell, so you can follow along with your eyes closed.")
                            : win.current.body
                        font.pixelSize: 16
                        opacity: 0.72
                    }

                    // How far into this step.
                    Rectangle {
                        Layout.topMargin: 20
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 220
                        Layout.preferredHeight: 3
                        radius: 1.5
                        color: win.tint(theme.foreground, 0.1)
                        opacity: backend.started && !backend.finished ? 1 : 0
                        Rectangle {
                            width: parent.width * Math.max(0, Math.min(1, backend.stepProgress))
                            height: parent.height
                            radius: 1.5
                            color: theme.accent
                        }
                    }
                    Label {
                        Layout.topMargin: 8
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("%1 left in this step").arg(win.clock(backend.stepRemaining))
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                        opacity: backend.started && !backend.finished ? 0.5 : 0
                    }

                    RowLayout {
                        Layout.topMargin: 24
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 18

                        IconButton {
                            glyph: "replay"
                            enabled: backend.started
                            ToolTip.text: qsTr("Start over")
                            onClicked: backend.restart()
                        }
                        IconButton {
                            glyph: "previous"
                            enabled: backend.started
                            ToolTip.text: qsTr("Previous step")
                            onClicked: backend.previous()
                        }
                        IconButton {
                            objectName: "playButton"
                            primary: true
                            glyphSize: 32
                            glyph: backend.running ? "pause" : "play"
                            ToolTip.text: backend.running ? qsTr("Pause") : backend.started && !backend.finished ? qsTr("Resume") : qsTr("Begin")
                            onClicked: backend.toggle()
                        }
                        IconButton {
                            glyph: "next"
                            enabled: !backend.finished
                            ToolTip.text: qsTr("Next step")
                            onClicked: backend.next()
                        }
                        IconButton {
                            glyph: "keyboard"
                            ToolTip.text: qsTr("Shortcuts")
                            onClicked: help.open()
                        }
                    }

                    Label {
                        Layout.topMargin: 14
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("Press Space to begin")
                        font.pixelSize: 12
                        // Hidden by opacity, so the layout doesn't jump when a session starts.
                        opacity: !backend.started || backend.finished ? 0.45 : 0
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 28
        background: Rectangle {
            color: theme.background
            border.color: win.tint(theme.foreground, 0.12)
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 10
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.bottomMargin: 8
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Begin, pause or resume") },
                    { keys: "→  N", action: qsTr("Next step") },
                    { keys: "←  P", action: qsTr("Previous step") },
                    { keys: "R", action: qsTr("Start over") },
                    { keys: "M", action: qsTr("Mute or unmute the soundscape") },
                    { keys: "V", action: qsTr("Voice guide on or off") },
                    { keys: "B", action: qsTr("Background music on or off") },
                    { keys: "↑  ↓", action: qsTr("Volume") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 72
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
