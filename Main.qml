import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtMultimedia

Window {
    id: root
    width: 1280
    height: 720 + colLayout.implicitHeight
    minimumHeight: 360
    minimumWidth: 640
    visible: true
    title: qsTr("Qt Player")

    CFFmpegDecoder {
        id: ffmpegDecoder
    }

    ColumnLayout {
        id: colLayout
        anchors.fill: parent

        Rectangle {
            id: videoRect
            Layout.alignment: Qt.AlignTop
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "black"

            VideoOutput {
                id: videoOutput
                anchors.fill: videoRect
                visible: true
            }
        }

        PlaybackSeekControl {
            id: seekControl
            Layout.fillWidth: true
            decoder: ffmpegDecoder
        }

        Rectangle {
            id: textRect
            radius: 5
            border.color: "black"
            border.width: 1
            Layout.fillWidth: true
            Layout.preferredHeight: 50
            Layout.leftMargin: 5
            Layout.rightMargin: 5

            TextInput {
                id: textInput
                anchors.left: textRect.left
                anchors.right: textRect.right
                anchors.verticalCenter: textRect.verticalCenter
                leftPadding: 10
                text: ""
                color: "black"
                selectByMouse: true
            }
        }

        RowLayout {
            id: rowLayout
            Layout.alignment: Qt.AlignHCenter

            Button {
                id: playBtn
                text: "play"
                Layout.preferredHeight: 50
                Layout.preferredWidth: 100
                Layout.bottomMargin: 5
                onClicked: {
                    ffmpegDecoder.url = textInput.text;
                    ffmpegDecoder.videoSink = videoOutput.videoSink;
                    ffmpegDecoder.startDecode();
                }
            }

            Button {
                id: stopBtn
                text: "stop"
                Layout.preferredHeight: 50
                Layout.preferredWidth: 100
                Layout.bottomMargin: 5
                onClicked: {
                    ffmpegDecoder.stopDecode();
                    videoOutput.clearOutput();
                }
            }

            Button {
                id: pauseBtn
                text: "pause"
                Layout.preferredHeight: 50
                Layout.preferredWidth: 100
                Layout.bottomMargin: 5
                onClicked: {
                    ffmpegDecoder.pause();
                }
            }
        }
    }
}
