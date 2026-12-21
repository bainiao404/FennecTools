package com.fennectools.core.protocol

sealed class FtMessage {
    data class Hello(val version: Int, val caps: Int, val name: String) : FtMessage()
    data object Ready : FtMessage()
    data class MouseMove(val dx: Short, val dy: Short) : FtMessage()
    data class MouseButton(val button: Int, val action: Int) : FtMessage()
    data class MouseScroll(val dx: Byte, val dy: Byte) : FtMessage()
    data class Key(val code: Int, val action: Int, val mods: Int) : FtMessage()
    data class Text(val fin: Boolean, val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is Text && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = fin.hashCode() * 31 + data.contentHashCode()
    }
    data class Hotkey(val presetId: Int) : FtMessage()

    /** 自定义快捷键键序直传（协议 v1.1/0.7.0）：1..8 步，每步 mods+vk。 */
    data class HotkeyKeys(val steps: List<HotkeyStep>) : FtMessage()

    /** 手柄按键单次点按（协议 v1.3/0.21.0）：button 用 ProtocolConsts.GamepadButton（1..16）。 */
    data class GamepadTap(val buttonId: Int) : FtMessage()

    /**
     * 手柄按键按住式按下/抬起（协议 v1.4/0.22.0）：区别于 GAMEPAD_TAP 的合成单次点按，
     * down/up 由发送端显式成对发出（摇杆按住语义）；button 用 ProtocolConsts.GamepadButton（1..16）。
     */
    data class GamepadBtn(val buttonId: Int, val down: Boolean) : FtMessage()

    /**
     * 虚拟手柄左摇杆轴（协议 v1.5/0.23.0）：**状态帧**（每帧携带完整当前状态）——x/y 为
     * XInput sThumbLX/LY 同语义（-32768..32767，0=居中，上推 y 为正）；发送侧 16ms 合并限频。
     */
    data class GamepadAxis(val x: Int, val y: Int) : FtMessage()
    data class ClipboardSet(val fin: Boolean, val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardSet && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = fin.hashCode() * 31 + data.contentHashCode()
    }

    /**
     * 消息中心文本分帧（0x60，协议 v2.0/0.40.0）：同一消息的所有分片共享
     * id/total/sentAtMs，且连续发送；total=完整 UTF-8 字节数；flags bit0=FIN。
     */
    data class MsgText(
        val id: Long,
        val sentAtMs: Long,
        val total: Int,
        val fin: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is MsgText && other.id == id && other.sentAtMs == sentAtMs &&
                other.total == total && other.fin == fin && other.data.contentEquals(data)

        override fun hashCode(): Int =
            id.hashCode() * 31 + sentAtMs.hashCode() * 31 + total * 31 + fin.hashCode() * 31 +
                data.contentHashCode()
    }

    /** 批量送达回执（0x61，双向）：1..32 个消息 id；无已读回执。 */
    data class MsgDelivered(val ids: List<Long>) : FtMessage()

    /**
     * 附件元数据（0x62，发起→接收）：单帧包含全部字段。messageId 为聊天消息 id
     * （共享文件夹下载=0）；tid 为发送端自增 u32；purpose 见 ProtocolConsts.Attachment。
     */
    data class MsgFileOffer(
        val messageId: Long,
        val tid: Int,
        val sentAtMs: Long,
        val purpose: Int,
        val name: String,
        val size: Long,
        val sha256: ByteArray,
        val caption: String,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is MsgFileOffer && other.messageId == messageId && other.tid == tid &&
                other.sentAtMs == sentAtMs && other.purpose == purpose && other.name == name &&
                other.size == size && other.sha256.contentEquals(sha256) &&
                other.caption == caption

        override fun hashCode(): Int =
            messageId.hashCode() * 31 + tid * 31 + sentAtMs.hashCode() * 31 + purpose * 31 +
                name.hashCode() * 31 + size.hashCode() * 31 + sha256.contentHashCode() * 31 +
                caption.hashCode()
    }

    /** 接收应答（0x63）：result 见 ProtocolConsts.Attachment.AcceptResult。 */
    data class MsgFileAccept(val tid: Int, val result: Int) : FtMessage()

    /** 附件数据块（0x64）：data ≤4092B。 */
    data class MsgFileData(val tid: Int, val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is MsgFileData && other.tid == tid && other.data.contentEquals(data)

        override fun hashCode(): Int = tid * 31 + data.contentHashCode()
    }

    /** 取消（0x65）：reason 见 ProtocolConsts.Attachment.CancelReason。 */
    data class MsgFileCancel(val tid: Int, val reason: Int) : FtMessage()

    /** 终态回执（0x66）：result 见 ProtocolConsts.Attachment.ResultCode。 */
    data class MsgFileResult(val tid: Int, val result: Int) : FtMessage()

    /** 输入中提示（0x67，预留）：当前不发送，收到后忽略。 */
    data class MsgTyping(val typing: Boolean) : FtMessage()

    /**
     * 任务栏镜像消息族（协议 v1.6/0.24.0，docs/protocol.md §4 TASKBAR_*）。
     * PC→手机快照 + 手机→PC 动作 + 图标拉取（PC 是唯一快照/图标发送方）。
     */

    /** 任务栏条目：[id] 双语义（运行窗口=HWND u64；固定未运行项=PC 端 .lnk 稳定 id），手机原样回发。 */
    data class TaskbarApp(
        val id: Long,
        val state: Int, // ProtocolConsts.Taskbar.ItemState
        val iconId: String, // 32 位小写 hex（16 字节 MD5）
        val title: String,
    )

    /** 任务栏快照（0x27，PC→手机）：**全量快照语义**——接收方整体替换当前列表。 */
    data class TaskbarSync(val items: List<TaskbarApp>) : FtMessage()

    /** 任务栏动作（0x28，手机→PC）：action 用 ProtocolConsts.Taskbar.Action（1=ACTIVATE 2=CLOSE 3=LAUNCH）。 */
    data class TaskbarAction(val id: Long, val action: Int) : FtMessage()

    /** 图标请求（0x29，手机→PC）：PC 端回 TASKBAR_ICON 分帧 PNG；iconId 32 位小写 hex。 */
    data class TaskbarIconRequest(val iconId: String) : FtMessage()

    /** 图标数据（0x2A，PC→手机）：flags bit0=FIN（同 TEXT 风格），按 iconId 分组累积至 FIN。 */
    data class TaskbarIcon(val iconId: String, val fin: Boolean, val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is TaskbarIcon && other.iconId == iconId && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = iconId.hashCode() * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /**
     * 画布磁贴板消息族（协议 v2.2/0.42.0，docs/protocol.md §4 TILE_*）。
     * PC 是唯一布局/动作源：TILE_SYNC 分片下发布局文档，手机点按只回发 boardId+tileId；
     * 图标按 iconId 拉取，TILE_RESULT 回执动作结果。
     */

    /**
     * 布局文档分片（0x79，PC→手机）：同一 revision 的分片按 offset 累积，FIN 后整包解析。
     * [total] 为完整文档字节数（≤128KiB）；[offset] 为本片起始偏移；flags bit0=FIN。
     */
    data class TileSync(
        val revision: Int,
        val total: Int,
        val offset: Int,
        val fin: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is TileSync && other.revision == revision && other.total == total &&
                other.offset == offset && other.fin == fin && other.data.contentEquals(data)

        override fun hashCode(): Int =
            revision * 31 + total * 31 + offset * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 磁贴点按（0x7A，手机→PC）：boardId 32 位小写 hex；tileId=板内 u16 稳定 id。 */
    data class TileAction(val boardId: String, val tileId: Int) : FtMessage()

    /** 磁贴动作结果（0x7B，PC→手机）：result 用 ProtocolConsts.Tile.Result（0..4）。 */
    data class TileResult(val boardId: String, val tileId: Int, val result: Int) : FtMessage()

    /** 磁贴图标/图片请求（0x7C，手机→PC）：iconId 32 位小写 hex。 */
    data class TileIconRequest(val iconId: String) : FtMessage()

    /**
     * 磁贴图标/图片数据（0x7D，PC→手机）：flags bit0=FIN、bit1=ERROR（ERROR 时 total=0、
     * data 为空）；total 为完整 PNG 字节数（≤512KiB）。
     */
    data class TileIcon(
        val iconId: String,
        val total: Int,
        val fin: Boolean,
        val error: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is TileIcon && other.iconId == iconId && other.total == total &&
                other.fin == fin && other.error == error && other.data.contentEquals(data)

        override fun hashCode(): Int =
            iconId.hashCode() * 31 + total * 31 + fin.hashCode() * 31 + error.hashCode() * 31 +
                data.contentHashCode()
    }

    /**
     * 音频镜像消息族（协议 v1.7/0.26.0，docs/protocol.md §4 AUDIO_*）。
     * PC→手机 AAC 连续流 + 手机→PC 启停请求与状态回报（PC 是唯一数据发送方，手机以 REQ 控制启停）。
     */

    /** 音频镜像启停请求（0x36，手机→PC）：on=1 开启 / 0 关闭。 */
    data class AudioReq(val on: Boolean) : FtMessage()

    /**
     * 音频流参数通告（0x37，PC→手机）：PC 收到 AUDIO_REQ(1) 后先发本帧再持续 AUDIO_DATA。
     * [codec] 用 [ProtocolConsts.Audio]（1=AAC-LC）；[asc] 为 AudioSpecificConfig（≤5B，
     * 作 MediaCodec 解码器 csd-0）；[bitrateKbps] 仅用于展示。
     */
    data class AudioCfg(
        val codec: Int,
        val sampleRate: Int,
        val channels: Int,
        val bitrateKbps: Int,
        val asc: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is AudioCfg && other.codec == codec && other.sampleRate == sampleRate &&
                other.channels == channels && other.bitrateKbps == bitrateKbps && other.asc.contentEquals(asc)
        override fun hashCode(): Int =
            codec * 31 + sampleRate * 31 + channels * 31 + bitrateKbps * 31 + asc.contentHashCode()
    }

    /** AAC 音频帧（0x38，PC→手机）：连续流（flags 保留恒 0，无 FIN 语义），一帧=1024 样本。 */
    data class AudioData(val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is AudioData && other.data.contentEquals(data)
        override fun hashCode(): Int = data.contentHashCode()
    }

    /** 播放缓冲状态回报（0x39，手机→PC）：每秒一次，仅诊断（PC 端记日志不参与流控）。 */
    data class AudioStat(val bufferedMs: Int, val underrunCount: Int, val droppedFrames: Int) : FtMessage()

    /** 音频流结束（0x3A，PC→手机）：reason 用 ProtocolConsts.Audio.StopReason（1=正常 2=失败 3=挂起）。 */
    data class AudioStop(val reason: Int) : FtMessage()

    /** 手机麦克风启停请求（0x3F，手机→PC，协议 v1.10/0.33.0）：on=1 开启 / 0 关闭。 */
    data class MicReq(val on: Boolean) : FtMessage()

    /**
     * 麦克风流参数通告（0x42，手机→PC）：手机启动编码器后、首帧 MIC_DATA 前发送。
     * [codec] 用 [ProtocolConsts.Mic]（1=AAC-LC）；[asc] 为编码器产出的 AudioSpecificConfig
     * （≤5B，48k mono=11 88），PC 作 MF 解码器 MF_MT_USER_DATA 尾部；[bitrateKbps] 仅展示。
     */
    data class MicCfg(
        val codec: Int,
        val sampleRate: Int,
        val channels: Int,
        val bitrateKbps: Int,
        val asc: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is MicCfg && other.codec == codec && other.sampleRate == sampleRate &&
                other.channels == channels && other.bitrateKbps == bitrateKbps && other.asc.contentEquals(asc)
        override fun hashCode(): Int =
            codec * 31 + sampleRate * 31 + channels * 31 + bitrateKbps * 31 + asc.contentHashCode()
    }

    /** AAC 麦克风帧（0x43，手机→PC）：连续流（flags 保留恒 0），一帧=1024 样本。 */
    data class MicData(val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is MicData && other.data.contentEquals(data)
        override fun hashCode(): Int = data.contentHashCode()
    }

    /** PC 渲染侧状态回报（0x44，PC→手机）：每秒一次，仅诊断（手机 UI 展示，不参与流控）。 */
    data class MicStat(val bufferedMs: Int, val underrunCount: Int, val droppedFrames: Int) : FtMessage()

    /** 麦克风流结束（0x45，PC→手机）：reason 用 ProtocolConsts.Mic.StopReason（1=正常 2=失败 3=挂起 4=端点冲突）。 */
    data class MicStop(val reason: Int) : FtMessage()

    /**
     * PC 文件夹映射消息族（协议 v1.11/0.36.0，docs/protocol.md §4 FOLDER_*）。
     * PC 端是唯一目录配置/数据源；手机端只读浏览/打开/下载/预览。
     */

    /** 共享文件夹快照条目：[id] 32 位小写 hex（MD5(规范化小写完整路径) 前 16B）；[itemCount] 可见直接子项数。 */
    data class FolderRoot(
        val id: String,
        val available: Boolean,
        val name: String,
        val path: String,
        val itemCount: Int,
        /** v2.1：PC 已允许该根手机写入（FOLDER_SYNC root flags bit1）。 */
        val writable: Boolean = false,
        /** v2.1：同步服务可用（root flags bit2）。 */
        val syncReady: Boolean = false,
    )

    /** 共享文件夹快照（0x46，PC→手机）：**全量替换语义**；空列表也会发送。 */
    data class FolderSync(val roots: List<FolderRoot>) : FtMessage()

    /** 目录列表请求（0x47，手机→PC）：path 为 root 内相对路径（"/" 分隔，空=root）。 */
    data class FolderListRequest(
        val reqId: Int,
        val rootId: String,
        val startIndex: Int,
        val path: String,
    ) : FtMessage()

    /** 目录条目：[flags] 见 ProtocolConsts.Folder.ENTRY_FLAG_*；[thumbId] 无缩略图时全 0。 */
    data class FolderEntry(
        val name: String,
        val flags: Int,
        val size: Long,
        val mtimeSec: Long,
        val thumbId: String,
    )

    /** 目录列表（0x48，PC→手机）：total 为可显示条目总数（>5000 截断，flags bit0=TRUNCATED）。 */
    data class FolderList(
        val reqId: Int,
        val rootId: String,
        val startIndex: Int,
        val total: Int,
        val result: Int,
        val flags: Int,
        val entries: List<FolderEntry>,
    ) : FtMessage()

    /** 文件/文件夹动作（0x49，手机→PC）：action 用 ProtocolConsts.Folder.Action（1..4）。 */
    data class FolderAction(
        val reqId: Int,
        val rootId: String,
        val action: Int,
        val path: String,
    ) : FtMessage()

    /** 动作结果回执（0x4A，PC→手机）：result 用 ProtocolConsts.Folder.Result（0..6）。 */
    data class FolderResult(val reqId: Int, val action: Int, val result: Int) : FtMessage()

    /** 缩略图请求（0x4B，手机→PC）：thumbId 32 位小写 hex。 */
    data class FolderThumbRequest(val thumbId: String) : FtMessage()

    /** 缩略图数据（0x4C，PC→手机）：PNG 分帧，flags bit0=FIN。 */
    data class FolderThumb(val thumbId: String, val fin: Boolean, val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is FolderThumb && other.thumbId == thumbId && other.fin == fin && other.data.contentEquals(data)

        override fun hashCode(): Int = thumbId.hashCode() * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 预览请求（0x4D，手机→PC）：kind 用 ProtocolConsts.Folder.PreviewKind（1=IMAGE 2=TEXT）。 */
    data class FolderPreviewRequest(
        val reqId: Int,
        val rootId: String,
        val kind: Int,
        val path: String,
    ) : FtMessage()

    /**
     * 预览内容（0x4E，PC→手机）：IMAGE=JPEG、TEXT=UTF-8；total=完整字节数；
     * flags bit0=FIN、bit1=TRUNCATED（仅末帧）。
     */
    data class FolderPreview(
        val reqId: Int,
        val kind: Int,
        val total: Int,
        val fin: Boolean,
        val truncated: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is FolderPreview && other.reqId == reqId && other.kind == kind &&
                other.total == total && other.fin == fin && other.truncated == truncated &&
                other.data.contentEquals(data)

        override fun hashCode(): Int =
            reqId * 31 + kind * 31 + total * 31 + fin.hashCode() * 31 + truncated.hashCode() * 31 +
                data.contentHashCode()
    }

    /**
     * 剪贴板图片（0x3B，PC→手机，协议 v1.8/0.30.0）：[id:u32][total:u32][flags:u8][data]。
     * id 会话内自增；total=PNG 完整字节数（1..4MiB）；flags bit0=FIN。同一 id 的分帧不交错，
     * 新 id 到达即丢弃未完成旧 id（latest-wins）。
     */
    data class ClipboardImage(val id: Int, val total: Int, val fin: Boolean, val data: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardImage && other.id == id && other.total == total &&
                other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = id * 31 + total * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 图片同步结果回报（0x3C，手机→PC）：result 用 ProtocolConsts.ClipboardImage.Result（0..4）。 */
    data class ClipboardImageAck(val id: Int, val result: Int) : FtMessage()

    /**
     * 快捷粘贴（0x3D，手机→PC，协议 v1.9/0.31.0）：[id:u32][kind:u8][total:u32][flags:u8][data]。
     * kind 用 ProtocolConsts.ClipboardPaste（1=文本 UTF-8 / 2=图片 PNG）；total=完整字节数；
     * flags bit0=FIN。同一 id 的分帧顺序发送，不与其他 id 交错。
     */
    data class ClipboardPaste(
        val id: Int,
        val kind: Int,
        val total: Int,
        val fin: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardPaste && other.id == id && other.kind == kind &&
                other.total == total && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int =
            id * 31 + kind * 31 + total * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 快捷粘贴结果回报（0x3E，PC→手机）：result 用 ProtocolConsts.ClipboardPaste.Result（0..4）。 */
    data class ClipboardPasteAck(val id: Int, val result: Int) : FtMessage()

    /**
     * 双剪贴板表消息族（0x80–0x8E，协议 v3.0）。PC 表由 PC 写入，安卓表由安卓写入；
     * 两端完整缓存两张表，镜像端永不新增/重排条目。旧 v2 剪贴板家族在 v3 退役。
     */

    /** 表条目元数据（快照/增量共用）：preview 最多 180 UTF-8 字节。 */
    data class ClipboardTableEntry(
        val id: Long,
        val kind: Int,
        val flags: Int,
        val createdAtMs: Long,
        val sizeBytes: Int,
        val width: Int,
        val height: Int,
        val sha256: ByteArray,
        val preview: String,
    ) {
        override fun equals(other: Any?): Boolean =
            other is ClipboardTableEntry && other.id == id && other.kind == kind &&
                other.flags == flags && other.createdAtMs == createdAtMs &&
                other.sizeBytes == sizeBytes && other.width == width && other.height == height &&
                other.sha256.contentEquals(sha256) && other.preview == preview

        override fun hashCode(): Int =
            id.hashCode() * 31 + kind * 31 + flags * 31 + createdAtMs.hashCode() * 31 +
                sizeBytes * 31 + width * 31 + height * 31 + sha256.contentHashCode() * 31 +
                preview.hashCode()
    }

    /** 源表元数据快照分页（0x80，源→镜像）：start/total 寻址整表，单帧最多 16 条。 */
    data class ClipboardTableSnapshot(
        val table: Int,
        val revision: Long,
        val start: Int,
        val total: Int,
        val flags: Int,
        val entries: List<ClipboardTableEntry>,
    ) : FtMessage()

    /**
     * 源表单条变更（0x81，源→镜像）：action 见 ProtocolConsts.ClipboardTable.DeltaAction；
     * ADD/UPDATE/PIN/UNPIN 带 entry，REMOVE/CLEAR/TRIM/RESET 只带 id（后三者 id=0）。
     */
    data class ClipboardTableDelta(
        val table: Int,
        val revision: Long,
        val action: Int,
        val id: Long,
        val entry: ClipboardTableEntry?,
    ) : FtMessage()

    /** 请求条目全文/图片（0x82，镜像→源）：镜像以 hash 校验本地缓存是否缺失。 */
    data class ClipboardTableItemRequest(
        val reqId: Int,
        val table: Int,
        val id: Long,
        val kind: Int,
        val sha256: ByteArray,
        val flags: Int,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardTableItemRequest && other.reqId == reqId && other.table == table &&
                other.id == id && other.kind == kind && other.sha256.contentEquals(sha256) &&
                other.flags == flags

        override fun hashCode(): Int =
            reqId * 31 + table * 31 + id.hashCode() * 31 + kind * 31 + sha256.contentHashCode() * 31 +
                flags
    }

    /** 条目内容分片（0x83，源→镜像）：flags bit0=FIN、bit1=ERROR（ERROR 时无 data/hash）。 */
    data class ClipboardTableItem(
        val reqId: Int,
        val table: Int,
        val id: Long,
        val kind: Int,
        val total: Int,
        val sha256: ByteArray,
        val fin: Boolean,
        val error: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardTableItem && other.reqId == reqId && other.table == table &&
                other.id == id && other.kind == kind && other.total == total &&
                other.sha256.contentEquals(sha256) && other.fin == fin && other.error == error &&
                other.data.contentEquals(data)

        override fun hashCode(): Int =
            reqId * 31 + table * 31 + id.hashCode() * 31 + kind * 31 + total * 31 +
                sha256.contentHashCode() * 31 + fin.hashCode() * 31 + error.hashCode() * 31 +
                data.contentHashCode()
    }

    /** 内容接收回执（0x84，镜像→源）：result 用 ProtocolConsts.ClipboardTable.Result。 */
    data class ClipboardTableItemAck(val reqId: Int, val table: Int, val id: Long, val result: Int) : FtMessage()

    /** 远端表管理/重拉快照（0x85，镜像→源）：action 用 ProtocolConsts.ClipboardTable.OpAction。 */
    data class ClipboardTableOp(val reqId: Int, val table: Int, val action: Int, val id: Long) : FtMessage()

    /** 表操作结果（0x86，源→镜像）：源执行后另发 DELTA，revision 为执行后的表版本。 */
    data class ClipboardTableResult(
        val reqId: Int,
        val table: Int,
        val action: Int,
        val result: Int,
        val revision: Long,
    ) : FtMessage()

    /** 按条目粘贴到 PC 光标（0x87，手机→PC）：flags bit0=只复制不注入 Ctrl+V。 */
    data class ClipboardPasteByEntry(val reqId: Int, val table: Int, val id: Long, val flags: Int) : FtMessage()

    /** 粘贴结果（0x88，PC→手机）：result 用 ProtocolConsts.ClipboardTable.Result。 */
    data class ClipboardPasteResult(val reqId: Int, val table: Int, val id: Long, val result: Int) : FtMessage()

    /** 请求安卓把条目写入系统剪贴板（0x89，PC→手机）。 */
    data class ClipboardApplyEntry(val reqId: Int, val table: Int, val id: Long, val flags: Int) : FtMessage()

    /** 应用结果（0x8A，手机→PC）。 */
    data class ClipboardApplyResult(val reqId: Int, val table: Int, val id: Long, val result: Int) : FtMessage()

    /** 文本页草稿直接写 PC 剪贴板（0x8B，手机→PC）：不分表、不注入。 */
    data class ClipboardApplyContent(
        val reqId: Int,
        val kind: Int,
        val total: Int,
        val fin: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardApplyContent && other.reqId == reqId && other.kind == kind &&
                other.total == total && other.fin == fin && other.data.contentEquals(data)

        override fun hashCode(): Int =
            reqId * 31 + kind * 31 + total * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 草稿写入结果（0x8C，PC→手机）。 */
    data class ClipboardContentResult(val reqId: Int, val result: Int) : FtMessage()

    /** 旧安卓历史一次性导入 PC 表（0x8D，手机→PC）：单条一条消息，可分帧。 */
    data class ClipboardTableImport(
        val reqId: Int,
        val kind: Int,
        val createdAtMs: Long,
        val total: Int,
        val sha256: ByteArray,
        val fin: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardTableImport && other.reqId == reqId && other.kind == kind &&
                other.createdAtMs == createdAtMs && other.total == total &&
                other.sha256.contentEquals(sha256) && other.fin == fin &&
                other.data.contentEquals(data)

        override fun hashCode(): Int =
            reqId * 31 + kind * 31 + createdAtMs.hashCode() * 31 + total * 31 +
                sha256.contentHashCode() * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 导入结果（0x8E，PC→手机）：OK 时 id 为 PC 表新分配的条目 id。 */
    data class ClipboardTableImportResult(val reqId: Int, val result: Int, val id: Long) : FtMessage()

    /**
     * 双向文件夹同步消息族（0x68–0x78，协议 v2.1/0.41.0）。
     * 手机是计划/冲突裁决方；PC 只提供 inventory、哈希与文件/目录原语。
     */

    /** PC 根目录变更通知（0x68，PC→手机）：generation 仅用于日志/去重。 */
    data class SyncChanged(val rootId: String, val generation: Long) : FtMessage()

    /** 开始同步会话（0x69，手机→PC）：[sessionId:u32][rootId:16B][flags]。 */
    data class SyncBegin(val sessionId: Int, val rootId: String, val flags: Int) : FtMessage()

    /** 会话受理/拒绝（0x6A，PC→手机）：result 见 ProtocolConsts.Sync.BeginResult。 */
    data class SyncBeginAck(
        val sessionId: Int,
        val rootId: String,
        val result: Int,
        val generation: Long,
    ) : FtMessage()

    /** PC inventory 条目：[flags] bit0=目录；size/mtimeMs 为 PC 侧当前值。 */
    data class SyncManifestEntry(
        val path: String,
        val isDir: Boolean,
        val size: Long,
        val mtimeMs: Long,
    )

    /**
     * PC inventory 分页（0x6B，PC→手机）：seq 从 0 连续，FIN 置位表示末页；
     * TRUNCATED/CASE_COLLISION 仅末页有意义。空目录树也会发送 count=0/FIN 帧。
     */
    data class SyncManifest(
        val sessionId: Int,
        val generation: Long,
        val seq: Int,
        val total: Int,
        val fin: Boolean,
        val truncated: Boolean,
        val caseCollision: Boolean,
        val entries: List<SyncManifestEntry>,
    ) : FtMessage()

    /** 冲突路径批量 SHA 查询（0x6C，手机→PC）。 */
    data class SyncHashRequest(
        val sessionId: Int,
        val reqId: Int,
        val paths: List<String>,
    ) : FtMessage()

    /** SHA 查询响应条目（path + 32B SHA-256）。 */
    data class SyncHashItem(val path: String, val sha256: ByteArray) {
        override fun equals(other: Any?): Boolean =
            other is SyncHashItem && other.path == path && other.sha256.contentEquals(sha256)
        override fun hashCode(): Int = path.hashCode() * 31 + sha256.contentHashCode()
    }

    /** SHA 查询响应（0x6D，PC→手机）。 */
    data class SyncHash(
        val sessionId: Int,
        val reqId: Int,
        val items: List<SyncHashItem>,
    ) : FtMessage()

    /** PC 侧批量建目录（0x6E，手机→PC）。 */
    data class SyncMkdir(
        val sessionId: Int,
        val reqId: Int,
        val paths: List<String>,
    ) : FtMessage()

    /** PC 侧批量删除（0x6F，手机→PC）。 */
    data class SyncDelete(
        val sessionId: Int,
        val reqId: Int,
        val paths: List<String>,
    ) : FtMessage()

    /** 批量目录/删除结果（0x70，PC→手机）：result 见 ProtocolConsts.Sync.OpResult。 */
    data class SyncOpResult(
        val sessionId: Int,
        val reqId: Int,
        val op: Int,
        val result: Int,
        val failed: Int,
    ) : FtMessage()

    /** PC→手机文件拉取请求（0x71）：expected 用于检测 manifest 后的并发修改。 */
    data class SyncPullRequest(
        val sessionId: Int,
        val xferId: Int,
        val path: String,
        val expectedSize: Long,
        val expectedMtimeMs: Long,
    ) : FtMessage()

    /** 拉取开始（0x72，PC→手机）：offset V1 恒 0，预留续传。 */
    data class SyncPullBegin(
        val sessionId: Int,
        val xferId: Int,
        val path: String,
        val size: Long,
        val mtimeMs: Long,
        val sha256: ByteArray,
        val offset: Long,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is SyncPullBegin && other.sessionId == sessionId && other.xferId == xferId &&
                other.path == path && other.size == size && other.mtimeMs == mtimeMs &&
                other.sha256.contentEquals(sha256) && other.offset == offset
        override fun hashCode(): Int =
            sessionId * 31 + xferId * 31 + path.hashCode() * 31 + size.hashCode() * 31 +
                mtimeMs.hashCode() * 31 + sha256.contentHashCode() * 31 + offset.hashCode()
    }

    /** 手机→PC 上传开始（0x73）：flags bit0 预留 overwrite。 */
    data class SyncPushBegin(
        val sessionId: Int,
        val xferId: Int,
        val path: String,
        val size: Long,
        val mtimeMs: Long,
        val sha256: ByteArray,
        val flags: Int,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is SyncPushBegin && other.sessionId == sessionId && other.xferId == xferId &&
                other.path == path && other.size == size && other.mtimeMs == mtimeMs &&
                other.sha256.contentEquals(sha256) && other.flags == flags
        override fun hashCode(): Int =
            sessionId * 31 + xferId * 31 + path.hashCode() * 31 + size.hashCode() * 31 +
                mtimeMs.hashCode() * 31 + sha256.contentHashCode() * 31 + flags
    }

    /** 上传接受/拒绝（0x74，PC→手机）：result 见 ProtocolConsts.Sync.FileAccept。 */
    data class SyncFileAccept(val sessionId: Int, val xferId: Int, val result: Int) : FtMessage()

    /** 文件数据块（0x75，双向）：offset 为本次 data 在文件内的起始偏移；flags bit0=FIN。 */
    data class SyncFileData(
        val sessionId: Int,
        val xferId: Int,
        val offset: Long,
        val fin: Boolean,
        val data: ByteArray,
    ) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is SyncFileData && other.sessionId == sessionId && other.xferId == xferId &&
                other.offset == offset && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int =
            sessionId * 31 + xferId * 31 + offset.hashCode() * 31 + fin.hashCode() * 31 +
                data.contentHashCode()
    }

    /** 文件终态（0x76，双向）：result 见 ProtocolConsts.Sync.FileResult；detail 可为空。 */
    data class SyncFileResult(
        val sessionId: Int,
        val xferId: Int,
        val result: Int,
        val detail: String = "",
    ) : FtMessage()

    /** 会话结束统计（0x77，手机→PC）：result 见 ProtocolConsts.Sync.EndResult。 */
    data class SyncEnd(
        val sessionId: Int,
        val result: Int,
        val added: Long,
        val updated: Long,
        val deleted: Long,
        val conflicts: Long,
        val failed: Long,
    ) : FtMessage()

    /** 取消会话/传输（0x78，双向）：只携带 sessionId。 */
    data class SyncCancel(val sessionId: Int) : FtMessage()

    /**
     * 局域网端点（0x51，PC→手机，协议 v1.12/0.37.0）：[flags][port:u16][pcId:16B][nameLen][name]
     * [addrCount][ipv4 4B × n]。pcId 用 32 位小写 hex；addresses 用点分 IPv4；
     * flags 见 ProtocolConsts.Lan.FLAG_*（LISTENING/PAIRING_ENABLED）。
     */
    data class LanInfo(
        val flags: Int,
        val port: Int,
        val pcId: String,
        val name: String,
        val addresses: List<String>,
    ) : FtMessage()

    /** 局域网端点刷新请求（0x52，手机→PC）：空载荷。 */
    data object LanInfoRequest : FtMessage()

    data class Ping(val timestamp: Long) : FtMessage()
    data class Pong(val timestamp: Long) : FtMessage()
    data class Bye(val reason: Int) : FtMessage()

    /** 兼容规则：未知 type 解码为 Unknown，由调用方丢弃（保留便于日志）。 */
    data class Unknown(val type: Int, val payload: ByteArray) : FtMessage() {
        override fun equals(other: Any?): Boolean =
            other is Unknown && other.type == type && other.payload.contentEquals(payload)
        override fun hashCode(): Int = type * 31 + payload.contentHashCode()
    }
}

data class ParsedFrame(val seq: Int, val message: FtMessage)

/** 协议级错误（载荷非法/超限），区别于传输层 IO 异常。 */
class ProtocolException(message: String) : java.io.IOException(message)
