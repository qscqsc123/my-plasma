/*
    SPDX-FileCopyrightText: 2017 Kai Uwe Broulik <kde@privat.broulik.de>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

// 从 Plasma 音量模型获取应用音频流，供 Dock 任务关联使用。
// Read application audio streams from Plasma's volume model so they can be associated with Dock tasks.
import QtQuick

import org.kde.plasma.private.volume as PlasmaPa

QtObject {
    id: pulseAudio

    signal streamsChanged()

    readonly property /*PlasmaPa.GlobalConfig — Plasma 音频全局配置*/ QtObject globalConfig: PlasmaPa.GlobalConfig { }

    // It's a JS object so we can do key lookup and don't need to take care of filtering duplicates.
    // 使用 JS 对象可以按键查找，也不必手动去重。
    property var pidMatches: new Set()

    // TODO Evict cache at some point, preferably if all instances of an application closed.
    // 待办：适时清理缓存，最好在一个应用的所有实例均已关闭时清理。
    function registerPidMatch(appName: string) {
        if (!hasPidMatch(appName)) {
            pidMatches.add(appName);

            // In case this match is new, notify that streams might have changed.
            // This way we also catch the case when the non-playing instance
            // shows up first.
            // 遇到新的匹配结果时发出音频流可能发生变化的通知，这样也能处理未播放的实例先出现的情况。
            // Only notify if we changed to avoid infinite recursion.
            // 仅在发生变化时通知，避免无限递归。
            streamsChanged();
        }
    }

    function hasPidMatch(appName: string): bool {
        return pidMatches.has(appName);
    }

    function findStreams(key: string, value: var): /*[QtObject] — 音频流对象数组*/ var {
        return findStreamsFn(stream => stream[key] === value);
    }

    function findStreamsFn(fn: var): var {
        const streams = [];
        for (let i = 0, count = instantiator.count; i < count; ++i) {
            const stream = instantiator.objectAt(i);
            if (fn(stream)) {
                streams.push(stream);
            }
        }
        return streams;
    }

    function streamsForAppId(appId: string): /*[QtObject] — 音频流对象数组*/ var {
        return findStreams("portalAppId", appId);
    }

    function streamsForAppName(appName: string): /*[QtObject] — 音频流对象数组*/ var {
        return findStreams("appName", appName);
    }

    function streamsForPid(pid: int): /*[QtObject] — 音频流对象数组*/ var {
        // skip stream that has portalAppId
        // app using portal may have a sandbox pid
        // 跳过带 portalAppId 的流，因为使用门户的应用可能返回沙箱内的 PID。
        const streams = findStreamsFn(stream => stream.pid === pid && !stream.portalAppId);

        if (streams.length === 0) {
            for (let i = 0, length = instantiator.count; i < length; ++i) {
                const stream = instantiator.objectAt(i) as StreamDelegate;

                if (stream.parentPid === -1) {
                    stream.parentPid = backend.parentPid(stream.pid);
                }

                if (stream.parentPid === pid) {
                    streams.push(stream);
                }
            }
        }

        return streams;
    }

    // QtObject has no default property, hence adding the Instantiator to one explicitly.
    // QtObject 没有默认属性，因此显式指定用于存放 Instantiator 的属性。
    readonly property Instantiator instantiator: Instantiator {
        model: PlasmaPa.PulseObjectFilterModel {
            filters: [ { role: "VirtualStream", value: false } ]
            sourceModel: PlasmaPa.SinkInputModel {}
        }

        component StreamDelegate: QtObject {
            id: delegate
            required property var model
            readonly property int pid: model.Client?.properties["application.process.id"] ?? 0
            // Determined on demand.
            // 按需确定。
            property int parentPid: -1
            readonly property string appName: model.Client?.properties["application.name"] ?? ""
            readonly property string portalAppId: model.Client?.properties["pipewire.access.portal.app_id"] ?? ""
            readonly property bool muted: model.Muted
            // whether there is nothing actually going on on that stream
            // 判断该音频流实际上是否处于空闲状态。
            readonly property bool corked: model.Corked
            readonly property int volume: model.Volume

            function mute(): void {
                model.Muted = true;
            }
            function unmute(): void {
                model.Muted = false;
            }
        }

        delegate: StreamDelegate { }

        onObjectAdded: (index, object) => pulseAudio.streamsChanged()
        onObjectRemoved: (index, object) => pulseAudio.streamsChanged()
    }

    readonly property int minimalVolume: PlasmaPa.PulseAudio.MinimalVolume
    readonly property int normalVolume: PlasmaPa.PulseAudio.NormalVolume
}
