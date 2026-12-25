import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    // Clamp to the usable screen minus frame/decorations; fall back to the
    // design size when the screen isn't known yet at startup.
    readonly property int availableW: screen ? Math.max(1, screen.desktopAvailableWidth - 32) : 1248
    readonly property int availableH: screen ? Math.max(1, screen.desktopAvailableHeight - 72) : 708
    readonly property bool tightLayout: height < 590
    minimumWidth: Math.min(660, availableW)
    minimumHeight: Math.min(560, availableH)
    width: Math.min(820, availableW)
    height: Math.min(610, availableH)
    visible: true
    title: "Smownload"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // Muted theme colors read too dark for secondary text; blend our own.
    readonly property color secondary: Qt.tint(theme.background,
        Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.85))
    readonly property bool typing: linkField.activeFocus || folderField.activeFocus
    property string quality: "best"
    property bool quitting: false

    // Small crisp icons, drawn as one-color SVGs tinted to the theme.
    function icon(name, color) {
        const paths = {
            link: "M3.9 12a3.1 3.1 0 0 1 3.1-3.1h4V7H7a5 5 0 0 0 0 10h4v-1.9H7A3.1 3.1 0 0 1 3.9 12zM8 13h8v-2H8zM17 7h-4v1.9h4a3.1 3.1 0 1 1 0 6.2h-4V17h4a5 5 0 0 0 0-10z",
            clipboard: "M19 2h-4.18C14.4.84 13.3 0 12 0c-1.3 0-2.4.84-2.82 2H5c-1.1 0-2 .9-2 2v16c0 1.1.9 2 2 2h14c1.1 0 2-.9 2-2V4c0-1.1-.9-2-2-2zm-7 0c.55 0 1 .45 1 1s-.45 1-1 1-1-.45-1-1 .45-1 1-1zm7 18H5V4h2v3h10V4h2v16z",
            folder: "M3 5a2 2 0 0 1 2-2h4l2 3h8a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
            download: "M11 3h2v8l3-3 1.4 1.4L12 15l-5.4-5.6L8 8l3 3zM5 17h14v2H5z",
            refresh: "M12 4a8 8 0 1 0 8 8h-2a6 6 0 1 1-6-6v3l5-4-5-4z",
            play: "M8 5l11 7-11 7z",
            help: "M12 2a10 10 0 1 0 0 20 10 10 0 0 0 0-20zm0 15.8a1.2 1.2 0 1 1 0-2.4 1.2 1.2 0 0 1 0 2.4zM12 7a3 3 0 0 1 3 3c0 2-3 2.2-3 4h-2c0-2.8 3-3 3-4a1 1 0 0 0-2 0H9a3 3 0 0 1 3-3z"
        };
        const svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='" + color + "' d='" + paths[name] + "'/></svg>";
        return "data:image/svg+xml;utf8," + encodeURIComponent(svg);
    }

    function startDownload() {
        backend.start(linkField.text, win.quality, folderField.text)
    }

    // Wrapping, width-limited tooltip for elided result text.
    component ResultTip: ToolTip {
        id: tip
        delay: 300
        width: Math.min(win.width - 60, 480)
        contentItem: Label {
            text: tip.text
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            maximumLineCount: 8
            elide: Text.ElideRight
            color: theme.foreground
        }
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
    }

    onActiveChanged: if (active) linkField.forceActiveFocus()
    Component.onCompleted: linkField.forceActiveFocus()

    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+L"; onActivated: { linkField.forceActiveFocus(); linkField.selectAll() } }
    Shortcut { sequence: "Ctrl+O"; enabled: !backend.busy; onActivated: backend.chooseFolder(folderField.text) }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "Return"; enabled: !win.typing && !help.opened && !cancelDialog.opened; onActivated: win.startDownload() }
    Shortcut { sequence: "Enter"; enabled: !win.typing && !help.opened && !cancelDialog.opened; onActivated: win.startDownload() }

    // Closing mid-download asks first rather than stranding ffmpeg.
    onClosing: function(close) {
        if (backend.busy && !win.quitting) {
            close.accepted = false
            cancelDialog.open()
        }
    }

    Connections {
        target: backend
        function onFinished() {
            cancelDialog.close()
            if (win.quitting) Qt.quit()
        }
        function onFolderSelected(path) { folderField.text = path }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        // Everything fits at the minimum size; the scroll fallback is only
        // for smaller windows or larger fonts.
        Flickable {
            id: viewport
            anchors.fill: parent
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: content.width
            contentHeight: content.height
            ScrollBar.vertical: ScrollBar { }
            ScrollBar.horizontal: ScrollBar { }

            Item {
                id: content
                width: Math.max(viewport.width, 600)
                height: Math.max(viewport.height, form.implicitHeight + 46)

                ColumnLayout {
                    id: form
                    anchors.fill: parent
                    anchors.margins: 30
                    anchors.topMargin: win.tightLayout ? 14 : 22
                    anchors.bottomMargin: win.tightLayout ? 16 : 24
                    spacing: 0

                    // Header: accent mark, wordmark, update check and help.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 30
                            Layout.preferredHeight: 30
                            radius: Math.min(8, theme.radius + 2)
                            color: theme.accent

                            Image {
                                anchors.centerIn: parent
                                width: 20
                                height: 20
                                sourceSize.width: 20
                                sourceSize.height: 20
                                source: win.icon("download", theme.accentForeground)
                            }
                        }
                        Label {
                            text: "smownload"
                            font.pixelSize: 23
                            font.bold: true
                            font.letterSpacing: -0.5
                            Layout.minimumWidth: 0
                            elide: Text.ElideRight
                        }
                        Label {
                            text: "v" + Qt.application.version
                            color: win.secondary
                            font.pixelSize: 12
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Item { Layout.fillWidth: true }

                        Label {
                            id: updateNote
                            visible: backend.updateStatus === "available" || backend.updateStatus === "current"
                                     || backend.updateStatus === "none" || backend.updateStatus === "error"
                            text: backend.updateStatus === "available" ? qsTr("v%1 available").arg(backend.latestVersion)
                                : backend.updateStatus === "current" ? qsTr("Up to date")
                                : backend.updateStatus === "none" ? qsTr("No releases yet")
                                : qsTr("Couldn't check")
                            color: backend.updateStatus === "error" ? theme.colors.red : win.secondary
                            font.pixelSize: 12
                            Layout.minimumWidth: 0
                            elide: Text.ElideRight
                        }
                        Button {
                            id: updateButton
                            objectName: "updateButton"
                            flat: true
                            text: backend.updateStatus === "available" ? qsTr("Get it")
                                  : backend.checking ? qsTr("Checking…") : qsTr("Check for updates")
                            font.pixelSize: 12
                            enabled: !backend.checking
                            Material.roundedScale: theme.radius
                            icon.source: win.icon("refresh", theme.foreground)
                            icon.width: 14
                            icon.height: 14
                            icon.color: "transparent"
                            onClicked: backend.updateStatus === "available" ? backend.openRelease() : backend.checkUpdates()
                        }
                        Button {
                            flat: true
                            implicitWidth: 32
                            text: "?"
                            font.bold: true
                            Material.roundedScale: theme.radius
                            onClicked: help.opened ? help.close() : help.open()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        Layout.topMargin: 16
                        Layout.bottomMargin: 20
                        color: theme.colors.selection
                        opacity: 0.6
                    }

                    // The link.
                    Label {
                        text: qsTr("Video link")
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Item {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 1
                        Layout.topMargin: 6
                        implicitHeight: linkField.implicitHeight

                        TextField {
                            id: linkField
                            objectName: "linkField"
                            anchors.fill: parent
                            font.pixelSize: 14
                            verticalAlignment: Text.AlignVCenter
                            selectByMouse: true
                            enabled: !backend.busy
                            // URLs stay left-to-right and the Paste button at the right
                            // edge, whatever the language's direction.
                            LayoutMirroring.enabled: false
                            LayoutMirroring.childrenInherit: true
                            Material.roundedScale: theme.radius
                            leftPadding: 34
                            rightPadding: pasteButton.width + 12
                            onAccepted: win.startDownload()

                            Image {
                                x: 10
                                anchors.verticalCenter: parent.verticalCenter
                                width: 16
                                height: 16
                                sourceSize.width: 16
                                sourceSize.height: 16
                                source: win.icon("link", win.secondary)
                            }
                            // Material floats the placeholder above the border; a plain
                            // hint inside the field reads better here.
                            Label {
                                anchors.fill: parent
                                leftPadding: linkField.leftPadding
                                rightPadding: linkField.rightPadding
                                verticalAlignment: Text.AlignVCenter
                                visible: linkField.text === "" && linkField.preeditText === ""
                                text: qsTr("Paste a video URL…")
                                color: win.secondary
                                font.pixelSize: 14
                            }
                        }
                        Button {
                            id: pasteButton
                            objectName: "pasteButton"
                            // Explicit x: even inside a mirrored window the button
                            // belongs at the field's right edge.
                            x: parent.width - width - 4
                            anchors.verticalCenter: parent.verticalCenter
                            implicitHeight: parent.height - 10
                            flat: true
                            enabled: !backend.busy
                            text: qsTr("Paste")
                            font.pixelSize: 12
                            Material.roundedScale: theme.radius
                            icon.source: win.icon("clipboard", win.secondary)
                            icon.width: 13
                            icon.height: 13
                            icon.color: "transparent"
                            background: Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: pasteButton.hovered || pasteButton.activeFocus
                                       ? Qt.tint(theme.background, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.18))
                                       : "transparent"
                            }
                            onClicked: { linkField.selectAll(); linkField.paste(); linkField.forceActiveFocus() }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 1
                        Layout.topMargin: 6
                        text: qsTr("YouTube   ·   In testing: X, Instagram, TikTok, Vimeo")
                        color: win.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    // Quality.
                    Label {
                        Layout.topMargin: win.tightLayout ? 10 : 18
                        text: qsTr("Quality")
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        implicitHeight: 42
                        opacity: backend.busy ? 0.5 : 1
                        radius: theme.radius
                        clip: true
                        color: Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.07))
                        border.color: theme.colors.selection

                        RowLayout {
                            anchors.fill: parent
                            spacing: 0

                            Repeater {
                                model: [
                                    { key: "best", label: qsTr("Best") },
                                    { key: "2160", label: qsTr("4K") },
                                    { key: "1080", label: qsTr("1080p") },
                                    { key: "720", label: qsTr("720p") },
                                    { key: "mp3", label: qsTr("MP3") }
                                ]
                                delegate: AbstractButton {
                                    id: segment
                                    required property var modelData
                                    required property int index
                                    objectName: "quality-" + modelData.key
                                    Layout.preferredWidth: 1
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    text: modelData.label
                                    enabled: !backend.busy
                                    onClicked: win.quality = modelData.key
                                    background: Rectangle {
                                        color: win.quality === segment.modelData.key
                                               ? theme.accent
                                               : segment.hovered || segment.activeFocus
                                                   ? Qt.tint(theme.background, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16))
                                                   : "transparent"
                                        border.color: segment.activeFocus ? theme.foreground : "transparent"
                                        border.width: segment.activeFocus ? 2 : 0
                                    }
                                    contentItem: Label {
                                        text: segment.text
                                        font.pixelSize: 13
                                        font.bold: win.quality === segment.modelData.key
                                        color: win.quality === segment.modelData.key
                                               ? theme.accentForeground : theme.foreground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }

                    // Where it lands.
                    Label {
                        Layout.topMargin: win.tightLayout ? 10 : 18
                        text: qsTr("Save to")
                        font.pixelSize: 13
                        font.bold: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        spacing: 8

                        TextField {
                            id: folderField
                            objectName: "folderField"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.preferredWidth: 1
                            text: backend.folder
                            selectByMouse: true
                            enabled: !backend.busy
                            Material.roundedScale: theme.radius
                            leftPadding: 34
                            onAccepted: win.startDownload()
                            onTextEdited: backend.clearPickerError()

                            Image {
                                x: 10
                                anchors.verticalCenter: parent.verticalCenter
                                width: 16
                                height: 16
                                sourceSize.width: 16
                                sourceSize.height: 16
                                source: win.icon("folder", win.secondary)
                            }
                        }
                        Button {
                            id: browseButton
                            objectName: "browseButton"
                            text: qsTr("Browse…")
                            enabled: !backend.busy
                            Material.roundedScale: theme.radius
                            onClicked: backend.chooseFolder(folderField.text)
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // What it's doing, or what went wrong. backend strings carry
                    // user and network text: always PlainText, never RichText.
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        visible: backend.status !== "idle" || backend.pickerError !== ""

                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.preferredWidth: 1
                            objectName: "pickerErrorText"
                            visible: backend.pickerError !== "" && !backend.busy
                            text: backend.pickerError
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            font.pixelSize: 12
                            color: theme.colors.red
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                id: statusText
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 1
                                objectName: "statusText"
                                visible: text !== ""
                                text: {
                                    if (backend.status === "error" || backend.status === "cancelled")
                                        return backend.detail
                                    if (backend.busy || backend.status === "done")
                                        return backend.title !== "" ? backend.title : backend.detail
                                    return ""
                                }
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                color: backend.status === "error" ? theme.colors.red : theme.foreground
                                wrapMode: backend.status === "error" ? Text.Wrap : Text.NoWrap
                                maximumLineCount: 2

                                HoverHandler { id: statusHover }
                                ResultTip {
                                    text: statusText.text
                                    visible: statusHover.hovered && statusText.truncated
                                }
                            }
                            // The percent keeps its own column so a long title can
                            // never elide it away.
                            Label {
                                objectName: "percentText"
                                visible: backend.busy && backend.progress >= 0
                                text: Math.round(backend.progress) + "%"
                                font.pixelSize: 12
                                color: win.secondary
                            }
                        }
                        ProgressBar {
                            id: progressBar
                            objectName: "progressBar"
                            Layout.fillWidth: true
                            visible: backend.busy
                            indeterminate: backend.progress < 0
                            value: Math.max(0, backend.progress) / 100
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: backend.status === "done" || backend.status === "cancelled" || backend.status === "error"
                            spacing: 16

                            Label {
                                id: detailText
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 1
                                objectName: "detailText"
                                visible: text !== ""
                                text: backend.status === "done" ? backend.detail : ""
                                textFormat: Text.PlainText
                                color: win.secondary
                                font.pixelSize: 11
                                elide: Text.ElideMiddle

                                HoverHandler { id: detailHover }
                                ResultTip {
                                    text: detailText.text
                                    visible: detailHover.hovered && detailText.truncated
                                }
                            }
                            Button {
                                id: openFileButton
                                objectName: "openFileButton"
                                visible: backend.status === "done"
                                flat: true
                                text: qsTr("Open file")
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                icon.source: win.icon("play", theme.accent)
                                icon.width: 13
                                icon.height: 13
                                icon.color: "transparent"
                                onClicked: backend.openFile()
                            }
                            Button {
                                id: openFolderButton
                                objectName: "openFolderButton"
                                visible: backend.status === "done"
                                flat: true
                                text: qsTr("Show in folder")
                                font.pixelSize: 12
                                Material.roundedScale: theme.radius
                                icon.source: win.icon("folder", theme.accent)
                                icon.width: 13
                                icon.height: 13
                                icon.color: "transparent"
                                onClicked: backend.openFolder()
                            }
                        }
                    }

                    // The one thing the window does.
                    Button {
                        id: downloadButton
                        objectName: "downloadButton"
                        Layout.fillWidth: true
                        Layout.topMargin: 12
                        implicitHeight: 46
                        topInset: 0
                        bottomInset: 0
                        text: backend.busy ? qsTr("Cancel") : qsTr("Download")
                        font.pixelSize: 15
                        font.bold: true
                        icon.source: win.icon("download", backend.busy ? theme.foreground : theme.accentForeground)
                        enabled: !backend.busy || backend.status !== "cancelling"
                        onClicked: backend.busy ? backend.cancel() : win.startDownload()
                        background: Rectangle {
                            color: backend.busy
                                   ? Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.1))
                                   : downloadButton.down ? Qt.darker(theme.accent, 1.12) : theme.accent
                            radius: theme.radius
                            border.width: downloadButton.activeFocus ? 2 : 0
                            border.color: theme.foreground
                            opacity: downloadButton.enabled ? 1 : 0.55
                        }
                        contentItem: RowLayout {
                            spacing: 8
                            Item { Layout.fillWidth: true }
                            Image {
                                Layout.preferredWidth: 16
                                Layout.preferredHeight: 16
                                sourceSize.width: 16
                                sourceSize.height: 16
                                source: downloadButton.icon.source
                            }
                            Label {
                                text: downloadButton.text
                                font: downloadButton.font
                                color: backend.busy ? theme.foreground : theme.accentForeground
                            }
                            Item { Layout.fillWidth: true }
                        }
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
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Enter", action: qsTr("Download the link") },
                    { keys: "Ctrl+L", action: qsTr("Focus the link field") },
                    { keys: "Ctrl+O", action: qsTr("Choose the folder") },
                    { keys: "F1 / Ctrl+?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Ctrl+W", action: qsTr("Close the window") },
                    { keys: "Ctrl+Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 84
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }

    Dialog {
        id: cancelDialog
        objectName: "cancelDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Cancel the download?")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: {
            if (backend.busy) {
                win.quitting = true
                backend.cancel()
            } else {
                Qt.quit()
            }
        }

        Label {
            text: qsTr("A download is still running.")
            LayoutMirroring.enabled: win.rightToLeft
        }
    }
}
