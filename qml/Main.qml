import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 1240
    height: 800
    minimumWidth: 820
    minimumHeight: 560
    visible: true
    title: "TensorPic"

    palette.window: "#202124"
    palette.base: "#151619"
    palette.alternateBase: "#2a2c30"
    palette.button: "#373a40"
    palette.buttonText: "#eceef2"
    palette.text: "#eceef2"
    palette.windowText: "#eceef2"
    palette.highlight: "#6699dc"
    palette.highlightedText: "#121820"
    color: palette.window

    readonly property var scales: [1, 2, 3, 4, 6, 8]
    property real split: 0.5
    property real zoom: 1.0
    property real panX: 0
    property real panY: 0
    property bool depthSelected: false
    readonly property bool showDepth: depthSelected && appController.renderedDepth.toString() !== ""
    readonly property bool canSaveLayer: showDepth ? appController.canSaveDepth : appController.canSave

    component NrSlider: ColumnLayout {
        id: control
        required property string caption
        property alias amount: slider.value
        property alias upperBound: slider.to
        signal moved()

        spacing: 0
        Label { text: control.caption + " · " + slider.value.toFixed(2) }
        Slider {
            id: slider
            Layout.fillWidth: true
            from: 0
            to: 2
            value: 1
            stepSize: 0.05
            onMoved: control.moved()
        }
    }

    function updateTuning() {
        appController.setTuning(intensity.amount, structure.amount, tone.amount, skin.amount,
                                sceneStyle.currentIndex, colorStrength.amount, transfer.amount, paperWhite.amount,
                                autoMask.checked)
    }

    function resetView() {
        zoom = 1
        panX = 0
        panY = 0
    }

    function openSaveDialog() {
        if (window.showDepth)
            depthSaveDialog.open()
        else
            saveDialog.open()
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.margins: 5
            Button { text: "Open Image"; onClicked: openDialog.open() }
            Button {
                objectName: "saveLayerButton"
                text: window.showDepth ? "Save Depth" : "Save Image"
                enabled: window.canSaveLayer
                onClicked: window.openSaveDialog()
            }
            Button { text: "Settings"; onClicked: settingsDialog.open() }
            Item { Layout.fillWidth: true }
            RowLayout {
                visible: appController.renderedDepth.toString() !== ""
                spacing: 2
                ButtonGroup { id: layerGroup }
                ToolButton {
                    objectName: "imageLayerButton"
                    text: "Image"
                    checkable: true
                    checked: !window.depthSelected
                    ButtonGroup.group: layerGroup
                    onClicked: window.depthSelected = false
                }
                ToolButton {
                    objectName: "depthLayerButton"
                    text: "Depth map"
                    checkable: true
                    checked: window.depthSelected
                    enabled: depthItem.status === Image.Ready
                    ButtonGroup.group: layerGroup
                    onClicked: window.depthSelected = true
                }
            }
            Item { Layout.fillWidth: true }
            ToolButton { text: "Fit"; onClicked: window.resetView() }
            Label { text: Math.round(window.zoom * 100) + "%"; rightPadding: 10 }
        }
    }

    Shortcut { sequences: [StandardKey.Open]; onActivated: openDialog.open() }
    Shortcut { sequences: [StandardKey.Save]; enabled: window.canSaveLayer; onActivated: window.openSaveDialog() }
    Shortcut {
        sequences: [StandardKey.Paste]
        onActivated: {
            appController.paste()
            window.resetView()
        }
    }

    FileDialog {
        id: openDialog
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.web)"]
        onAccepted: {
            appController.open(selectedFile)
            window.resetView()
        }
    }

    FileDialog {
        id: saveDialog
        fileMode: FileDialog.SaveFile
        nameFilters: ["PNG (*.png)", "JPEG (*.jpg *.jpeg)", "WebP (*.webp)"]
        defaultSuffix: ["png", "jpg", "webp"][Math.max(0, selectedNameFilter.index)]
        onAccepted: appController.save(selectedFile, Math.round(effectSlider.value))
    }

    FileDialog {
        id: depthSaveDialog
        title: "Save depth map"
        fileMode: FileDialog.SaveFile
        nameFilters: ["16-bit PNG (*.png)"]
        defaultSuffix: "png"
        onAccepted: appController.saveDepth(selectedFile)
    }

    FileDialog {
        id: depthDialog
        title: "Select reversed-Z depth PNG"
        nameFilters: ["PNG (*.png)"]
        onAccepted: appController.setGuide(selectedFile)
    }

    FileDialog {
        id: modelDialog
        title: "Select a Depth Anything V2 Small ONNX model"
        nameFilters: ["ONNX models (*.onnx)"]
        onAccepted: appController.setDepthModel(selectedFile)
    }

    FolderDialog {
        id: runtimeDialog
        title: "Select the folder containing nvngx_dlssnr.dll"
        onAccepted: appController.setRuntime(selectedFolder)
    }


    Dialog {
        id: settingsDialog
        anchors.centerIn: parent
        width: Math.min(760, window.width - 48)
        height: Math.min(540, window.height - 60)
        title: "Settings"
        modal: true
        standardButtons: Dialog.Close

        contentItem: ColumnLayout {
            Label { text: "NGX runtime folder" }
            RowLayout {
                TextField {
                    id: runtimePath
                    text: appController.runtime
                    placeholderText: "Folder or path to nvngx_dlssnr.dll"
                    selectByMouse: true
                    Layout.fillWidth: true
                    onEditingFinished: appController.setRuntimePath(text)
                }
                Button { text: "Browse"; onClicked: runtimeDialog.open() }
                Button {
                    text: "Probe"
                    enabled: !appController.busy
                    onClicked: {
                        appController.setRuntimePath(runtimePath.text)
                        appController.probe()
                    }
                }
            }
            Label { text: "Direct D3D12 Neural Rendering" }
            Label { text: "Depth guide (reversed-Z PNG, white near)" }
            RowLayout {
                TextField {
                    text: appController.guide
                    placeholderText: appController.depthModel ? "Use the ONNX model" : "Flat depth diagnostic plane"
                    readOnly: true
                    Layout.fillWidth: true
                }
                Button { text: "Browse"; onClicked: depthDialog.open() }
                Button { text: "Clear"; enabled: appController.guide.length > 0; onClicked: appController.setGuide("") }
            }
            Label { visible: appController.hasDepthModel; text: "Depth Anything V2 Small (ONNX / DirectML)" }
            RowLayout {
                visible: appController.hasDepthModel
                TextField { text: appController.depthModel; readOnly: true; Layout.fillWidth: true }
                Button { text: "Browse"; onClicked: modelDialog.open() }
                Button { text: "Clear"; enabled: appController.depthModel.length > 0; onClicked: appController.setDepthModel("") }
            }
            Label { text: appController.status; wrapMode: Text.Wrap; Layout.fillWidth: true }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    text: appController.log
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                }
            }
        }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 10

        Rectangle {
            id: viewport
            objectName: "imageViewport"
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: sidebar.left
            anchors.rightMargin: 14
            color: "#151619"
            clip: true

            Label {
                anchors.centerIn: parent
                text: "Open, drop or paste a PNG, JPEG or WebP image"
                visible: originalItem.status !== Image.Ready
            }
            Image {
                id: originalItem
                visible: false
                source: appController.original
                asynchronous: true
                cache: false
                sourceSize.width: 4096
                sourceSize.height: 4096
            }
            Image {
                id: neuralItem
                visible: false
                source: appController.result
                asynchronous: true
                cache: false
                sourceSize.width: 4096
                sourceSize.height: 4096

                onStatusChanged: {
                    if (status === Image.Ready)
                        window.split = 0.5
                }
            }

            QtObject {
                id: zoomState
                readonly property bool hasImage: originalItem.status === Image.Ready
            }

            Item {
                id: canvas
                objectName: "imageCanvas"
                readonly property real fit: originalItem.implicitWidth > 0 && originalItem.implicitHeight > 0
                    ? Math.min(viewport.width / originalItem.implicitWidth, viewport.height / originalItem.implicitHeight)
                    : 1
                width: originalItem.implicitWidth * fit * window.zoom
                height: originalItem.implicitHeight * fit * window.zoom
                x: (viewport.width - width) / 2 + window.panX
                y: (viewport.height - height) / 2 + window.panY
                visible: originalItem.status === Image.Ready

                ShaderEffect {
                    anchors.fill: parent
                    visible: !window.showDepth
                    property var originalTexture: originalItem
                    property var resultTexture: neuralItem.status === Image.Ready ? neuralItem : originalItem
                    property real effect: before.checked ? 0 : effectSlider.value / 100
                    property real split: window.split
                    property real compare: compareBox.checked ? 1 : 0
                    property real hasResult: neuralItem.status === Image.Ready ? 1 : 0
                    fragmentShader: "qrc:/shaders/preview.frag.qsb"
                }

                Image {
                    id: depthItem
                    objectName: "depthLayerImage"
                    anchors.fill: parent
                    source: appController.renderedDepth
                    asynchronous: true
                    cache: false
                    sourceSize.width: 4096
                    sourceSize.height: 4096
                    retainWhileLoading: true
                    fillMode: Image.Stretch
                    visible: window.showDepth
                    onSourceChanged: if (source.toString() === "") window.depthSelected = false
                }

                Rectangle {
                    id: divider
                    x: canvas.width * window.split - width / 2
                    width: 2
                    height: canvas.height
                    color: "#f0f2f5"
                    visible: !window.showDepth && neuralItem.status === Image.Ready && compareBox.checked && !before.checked
                    MouseArea {
                        anchors.fill: parent
                        anchors.leftMargin: -9
                        anchors.rightMargin: -9
                        cursorShape: Qt.SizeHorCursor
                        acceptedButtons: Qt.LeftButton
                        onPositionChanged: mouse => {
                            if (pressed && canvas.width > 0)
                                window.split = Math.max(0, Math.min(1,
                                    mapToItem(canvas, mouse.x, 0).x / canvas.width))
                        }
                    }
                }
            }

            Label {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 10
                visible: window.showDepth
                padding: 8
                text: appController.renderedDepthLabel
                background: Rectangle { radius: 4; color: "#d9252629" }
            }

            DragHandler {
                id: panHandler
                target: null
                acceptedButtons: Qt.MiddleButton
                onTranslationChanged: delta => {
                    window.panX += delta.x
                    window.panY += delta.y
                }
            }

            WheelHandler {
                id: wheelHandler
                target: null
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => {
                    if (!zoomState.hasImage) { event.accepted = true; return }

                    const p = wheelHandler.point.position
                    const dx = p.x - viewport.width / 2
                    const dy = p.y - viewport.height / 2

                    const oldZoom = window.zoom
                    const factor = Math.pow(1.0015, event.angleDelta.y)
                    const newZoom = Math.max(0.2, Math.min(16, oldZoom * factor))
                    if (newZoom === oldZoom) { event.accepted = true; return }

                    const worldX = (dx - window.panX) / oldZoom
                    const worldY = (dy - window.panY) / oldZoom

                    window.panX = dx - worldX * newZoom
                    window.panY = dy - worldY * newZoom
                    window.zoom = newZoom
                    event.accepted = true
                }
            }

            DropArea {
                anchors.fill: parent
                onDropped: drop => {
                    if (drop.hasUrls && drop.urls.length > 0) {
                        appController.open(drop.urls[0])
                        window.resetView()
                    }
                }
            }
        }

        ColumnLayout {
            id: sidebar
            objectName: "settingsSidebar"
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            width: 250

            ScrollView {
                id: settingsScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: Math.max(0, availableWidth - effectiveScrollBarWidth - 6)
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                ColumnLayout {
                    width: settingsScroll.contentWidth
                    spacing: 7
                    Label { text: "Upscale Factor" }
                    ComboBox {
                        Layout.fillWidth: true
                        model: ["1×", "2×", "3×", "4×", "6×", "8×"]
                        onActivated: index => appController.setScale(window.scales[index])
                    }
                    Label { text: "DLSS Layers" }
                    ComboBox {
                        Layout.fillWidth: true
                        model: ["1×", "2×", "3×", "4×", "5×", "6×", "7×", "8×"]
                        onActivated: index => appController.setLayers(index + 1)
                    }
                    Label { text: "Effect Opacity · " + Math.round(effectSlider.value) + "%" }
                    Slider { id: effectSlider; Layout.fillWidth: true; from: 0; to: 100; value: 100; stepSize: 1 }

                    Label { text: "NR Style" }
                    ComboBox {
                        id: sceneStyle
                        Layout.fillWidth: true
                        model: ["Standard", "Natural", "Cinematic"]
                        onActivated: window.updateTuning()
                    }
                    NrSlider {
                        id: intensity
                        Layout.fillWidth: true
                        caption: "Neural Intensity"
                        onMoved: window.updateTuning()
                    }
                    NrSlider {
                        id: structure
                        Layout.fillWidth: true
                        caption: "Scene Structure"
                        onMoved: window.updateTuning()
                    }
                    NrSlider {
                        id: tone
                        Layout.fillWidth: true
                        caption: "Local Tone"
                        onMoved: window.updateTuning()
                    }
                    CheckBox {
                        id: autoMask
                        text: "Automatic Mask"
                        onToggled: window.updateTuning()
                    }
                    NrSlider {
                        id: skin
                        Layout.fillWidth: true
                        enabled: autoMask.checked
                        caption: "Skin Structure"
                        onMoved: window.updateTuning()
                    }
                    NrSlider {
                        id: colorStrength
                        Layout.fillWidth: true
                        caption: "Color Strength"
                        upperBound: 1
                        onMoved: window.updateTuning()
                    }
                    NrSlider {
                        id: transfer
                        Layout.fillWidth: true
                        caption: "Luminance Transfer Strength"
                        upperBound: 1
                        onMoved: window.updateTuning()
                    }
                    NrSlider {
                        id: paperWhite
                        Layout.fillWidth: true
                        caption: "Scene Paper-White Scale"
                        upperBound: 16
                        onMoved: window.updateTuning()
                    }
                    CheckBox { objectName: "livePreviewCheckbox"; text: "Live Preview"; onToggled: appController.setLive(checked) }
                    CheckBox { id: compareBox; text: "Before / After"; enabled: !window.showDepth; checked: true; onToggled: { if(checked) window.split = 0.5 } }
                    CheckBox { id: before; text: "Show Original"; enabled: !window.showDepth }
                }
            }
            RowLayout {
                objectName: "renderActions"
                Button { text: "Render"; enabled: !appController.busy && originalItem.status === Image.Ready; onClicked: appController.render() }
                Button { text: "Cancel"; enabled: appController.busy; onClicked: appController.cancel() }
            }
            ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: 100
                value: appController.progress
                indeterminate: appController.busy && value === 0
            }
            Label { text: appController.status; Layout.fillWidth: true; wrapMode: Text.Wrap }
        }
    }

    footer: ToolBar {
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 6
            spacing: 3
            Label {
                Layout.fillWidth: true
                text: appController.gpu + (appController.vram ? "   |   VRAM " + appController.vram : "")
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: "Source " + appController.sourceSize + "   |   Output " + appController.outputSize
                      + "   |   " + appController.progress + "%   |   " + appController.elapsed + "   |   " + appController.status
                elide: Text.ElideRight
            }
        }
        implicitHeight: 49
    }
}
