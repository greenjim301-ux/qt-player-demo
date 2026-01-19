// Copyright (C) 2024 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

Item {
    id: seekController
    required property CFFmpegDecoder decoder
    //property alias busy: slider.pressed

    implicitHeight: 60

    function formatToMinutes(milliseconds) {
        const min = Math.floor(milliseconds / 60000);
        const sec = ((milliseconds - min * 60000) / 1000).toFixed(1);
        return `${min}:${sec.padStart(4, 0)}`;
    }

    RowLayout {
        anchors.fill: parent
        spacing: 10

        //! [0]
        Label {
            id: currentTime
            Layout.leftMargin: 10
            Layout.preferredWidth: 50
            text: seekController.formatToMinutes(seekController.decoder.position)
            horizontalAlignment: Text.AlignLeft
            font.pixelSize: 16
            color: "black"
        }
        //! [0]

        // Slider {
        //     id: slider
        //     Layout.fillWidth: true
        //     enabled: seekController.decoder.seekable
        //     value: seekController.decoder.position / seekController.decoder.duration
        //     onMoved: seekController.decoder.setPosition(value * seekController.decoder.duration)
        // }
        Item {
            id: customSlider
            Layout.fillWidth: true
            Layout.leftMargin: 10
            // width: parent.width
            // height: 60

            property real value: seekController.decoder.position
            property real minimumValue: 0
            property real maximumValue: seekController.decoder.duration
            property real hoverValue: 0
            property bool showTooltip: false

            // Background track
            Rectangle {
                id: track
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                height: 12
                radius: 6
                color: "#4a5568"

                // Progress fill
                Rectangle {
                    id: progressFill
                    height: parent.height
                    width: parent.width * ((customSlider.value - customSlider.minimumValue) / (customSlider.maximumValue - customSlider.minimumValue))
                    radius: parent.radius
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop {
                            position: 0.0
                            color: "#3b82f6"
                        }
                        GradientStop {
                            position: 1.0
                            color: "#60a5fa"
                        }
                    }
                }

                // Mouse area for interaction
                MouseArea {
                    id: mouseArea
                    anchors.fill: parent
                    hoverEnabled: true

                    onPositionChanged: {
                        var pos = Math.max(0, Math.min(mouseX, track.width));
                        var percentage = pos / track.width;
                        customSlider.hoverValue = customSlider.minimumValue + percentage * (customSlider.maximumValue - customSlider.minimumValue);

                        if (pressed) {
                            //customSlider.value = customSlider.hoverValue;
                            seekController.decoder.setPosition(customSlider.hoverValue);
                        }
                    }

                    onPressed: {
                        var pos = Math.max(0, Math.min(mouseX, track.width));
                        var percentage = pos / track.width;
                        //customSlider.value = customSlider.minimumValue + percentage * (customSlider.maximumValue - customSlider.minimumValue);
                        var dv = customSlider.minimumValue + percentage * (customSlider.maximumValue - customSlider.minimumValue);
                        seekController.decoder.setPosition(dv);
                    }

                    onEntered: {
                        customSlider.showTooltip = true;
                    }

                    onExited: {
                        if (!pressed) {
                            customSlider.showTooltip = false;
                        }
                    }

                    onReleased: {
                        if (!containsMouse) {
                            customSlider.showTooltip = false;
                        }
                    }
                }

                // Hover tooltip
                Rectangle {
                    id: tooltip
                    visible: customSlider.showTooltip
                    width: tooltipText.width + 20
                    height: 40
                    radius: 8
                    color: "#1a202c"
                    border.color: "#4a5568"
                    border.width: 1

                    x: {
                        var pos = mouseArea.mouseX;
                        var halfWidth = width / 2;
                        if (pos < halfWidth)
                            return 0;
                        if (pos > track.width - halfWidth)
                            return track.width - width;
                        return pos - halfWidth;
                    }

                    y: -height - 15

                    Text {
                        id: tooltipText
                        anchors.centerIn: parent
                        //text: Math.round(customSlider.hoverValue)
                        text: seekController.formatToMinutes(customSlider.hoverValue)
                        font.pixelSize: 18
                        font.bold: true
                        color: "white"
                    }

                    // Arrow pointing down
                    Canvas {
                        width: 16
                        height: 8
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.bottom

                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.clearRect(0, 0, width, height);
                            ctx.fillStyle = "#1a202c";
                            ctx.beginPath();
                            ctx.moveTo(width / 2, height);
                            ctx.lineTo(0, 0);
                            ctx.lineTo(width, 0);
                            ctx.closePath();
                            ctx.fill();
                        }
                    }

                    Behavior on x {
                        NumberAnimation {
                            duration: 50
                        }
                    }
                }
            }

            // Slider handle
            Rectangle {
                id: handle
                width: 24
                height: 24
                radius: 12
                color: "white"
                border.color: "#3b82f6"
                border.width: 4
                anchors.verticalCenter: track.verticalCenter

                x: customSlider.maximumValue == customSlider.minimumValue ? 0 - width / 2 : track.width * ((customSlider.value - customSlider.minimumValue) / (customSlider.maximumValue - customSlider.minimumValue)) - width / 2

                Behavior on x {
                    NumberAnimation {
                        duration: 100
                    }
                }

                layer.enabled: true
                // layer.effect: DropShadow {
                //     horizontalOffset: 0
                //     verticalOffset: 2
                //     radius: 8
                //     samples: 16
                //     color: "#40000000"
                // }
            }
        }

        //! [1]
        Label {
            id: totalTime
            Layout.preferredWidth: 50
            Layout.rightMargin: 10
            text: seekController.formatToMinutes(seekController.decoder.duration)
            horizontalAlignment: Text.AlignLeft
            font.pixelSize: 16
            color: "black"
        }
        //! [1]
    }
}
