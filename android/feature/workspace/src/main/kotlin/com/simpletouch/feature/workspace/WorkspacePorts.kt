package com.simpletouch.feature.workspace

import android.net.Uri
import androidx.compose.ui.graphics.ImageBitmap
import com.simpletouch.protocol.CustomHotkey

/**
 * 工作台装配端口（0.18.0）：workspace 定义、app 实现（依赖倒置，无编译期反向依赖）——
 * 替代旧 WorkspaceScreen 30 参中的 18 个散装 lambda，按能力域分组收拢：
 * 新增反馈通道 = 新增一个端口接口 + app 一个实现 + 弹层一处挂载，不再扩散参数。
 *
 * 约定：弹层目录 id 仍为字符串标识域（`builtin:<名>`/`file:<名>`，与 app 层播放器/
 * 仓库列表键一致）；端口实现读取 Compose 状态（播放器列表/全局增益），组合期订阅。
 */
interface SchemeEditorPort {
    /** 编辑态草稿回写（画布拖动/滑杆/形状/增删/弹层确认统一入口）。 */
    fun onDraftChange(scheme: LayoutScheme)

    /** 保存草稿（写回方案库并激活）。 */
    fun save()

    /** 放弃编辑（丢弃草稿）。 */
    fun cancel()

    /** 草稿另存为新方案；到方案数上限返回 false（弹层保持打开）。 */
    fun saveAsNew(name: String): Boolean
}

/** 自定义快捷键编辑入口（画布 picker「新建」与自定义按钮长按编辑）。 */
interface CustomKeyPort {
    fun edit(key: CustomHotkey)
    fun create()
}

/** 音效资源端口（0.15.0 语义）：试听不受总开关限制（开关只管触发路径，app 装配点判断）。 */
interface SoundPort {
    val items: List<ResourceItem>
    val globalGain: Float
    fun preview(id: String, gain: Float?)
    fun delete(id: String)

    /** SAF 导入（同步 IO，弹层内切线程）；返回新标识（重名避让），失败 null。 */
    fun import(uri: Uri): String?
}

/** 图标资源端口（0.16.0 语义）：resolve 为组合期纯缓存查询（未就绪/失效返回 null 回退文字）。 */
interface IconPort {
    val items: List<ResourceItem>
    fun resolve(fileName: String): ImageBitmap?
    fun delete(id: String)
    fun import(uri: Uri): String?
}

/** 震动资源端口（0.17.0 语义）：试震/编辑不受总开关限制；无马达设备播放侧优雅降级。 */
interface VibePort {
    val items: List<ResourceItem>
    val globalGain: Float
    val supportsAmplitudeControl: Boolean
    fun preview(id: String, gain: Float?)

    /** 编辑器草稿试震（未保存段序列，app 层同源缩放）。 */
    fun previewDraft(segments: List<VibeSegment>, gain: Float)
    fun delete(id: String)

    /** 编辑器保存自定义模式（同步 IO）；返回实际标识（重名避让=每次保存新文件），失败 null。 */
    fun saveCustom(name: String, segments: List<VibeSegment>): String?
}

/**
 * 任务栏条目（0.24.0）：PC 任务栏快照条目的 workspace 侧值类型（TaskbarSync.item 镜像）——
 * [id] 双语义（运行窗口=HWND；固定未运行项=PC 端 .lnk 稳定 id），手机原样回发动作。
 */
data class TaskbarItem(
    val id: Long,
    val state: Int, // ProtocolConsts.Taskbar.ItemState
    val iconId: String, // 32 位小写 hex 缓存键
    val title: String,
)

/**
 * 任务栏端口（0.24.0）：运行态快照由 app 层从 SessionController 转接（TaskbarSync 全量
 * 替换语义），动作发送走 InputEvent.TaskbarAction（caps.taskbar 门控由 UI 侧
 * WidgetCapabilities 保证），图标经 [resolveIcon] 纯缓存查询（miss 由 app 层去重发 REQ 拉取）。
 */
interface TaskbarPort {
    /** 当前任务栏快照（全量替换；未连接/不支持时为空列表=组件渲染占位）。 */
    val items: List<TaskbarItem>

    /** 组件运行态是否可用（已连接且 caps.taskbar——与 WidgetCapabilities.isEnabled 同源）。 */
    val supported: Boolean

    /** 图标解析：组合期纯缓存查询（缺失返回 null=占位渲染，app 层按需发 REQ 拉取）。 */
    fun resolveIcon(iconId: String): ImageBitmap?

    /** 发送任务栏动作（ACTIVATE/CLOSE/LAUNCH；id=快照条目 id 原样回发）。 */
    fun sendAction(id: Long, action: Int)
}

/** 剪贴板历史条目在 workspace 侧的只读投影（0.35.0；不携带真实文件路径）。 */
enum class ClipboardEntryKind { TEXT, IMAGE }

data class ClipboardEntry(
    val id: Long,
    val kind: ClipboardEntryKind,
    /** 文本=折叠换行/截断后的预览；图片="图片 W×H"。 */
    val preview: String,
    /** 文本字符数（图片=0，列表元信息用）。 */
    val charCount: Int,
    val width: Int,
    val height: Int,
    val byteSize: Int,
    val receivedAtMs: Long,
)

/** 快捷粘贴进度（0.35.0）：[fraction] 总字节未知时为 null（进度条 indeterminate）。 */
data class ClipboardPasteInfo(
    val waitingAck: Boolean,
    val fraction: Float?,
)

/**
 * 剪贴板端口（0.35.0）：workspace 定义、app 实现（依赖倒置，workspace 不依赖
 * feature:clipboard）——历史只读投影 + 快捷粘贴/复制/存相册/删除动作。
 *
 * 状态可观察性：[items] 由 app 读 ClipboardController 的 SnapshotStateList 投影，
 * [pasting] 读其 Compose 状态；组件面/弹层组合期读取即随同步与粘贴进度重组。
 */
interface ClipboardPort {
    /** 历史（最新在前）。 */
    val items: List<ClipboardEntry>

    /** 正在发送/等待 ACK；null=空闲。 */
    val pasting: ClipboardPasteInfo?

    /** 图片缩略图（纯缓存/采样解码查询；文本或失败返回 null=占位图标）。 */
    fun thumbnail(entry: ClipboardEntry): ImageBitmap?

    /** 粘贴条目到 PC 光标处（主线程；条目已被淘汰由 app 层兜底提示）。 */
    fun paste(id: Long)

    fun cancelPaste()

    /** 文本条目复制到手机剪贴板（app 层可带 Toast 反馈）。 */
    fun copyTextToPhone(id: Long)

    /** 图片条目保存到相册（app 层复用现有权限路径）。 */
    fun saveImageToGallery(id: Long)

    fun delete(id: Long)
}

// ===== 0.36.0 文件夹映射（PC 端配置目录；手机只读） =====

/** PC 共享文件夹（FOLDER_SYNC 条目投影；rootId 32 位小写 hex）。 */
data class FolderRoot(
    val id: String,
    val available: Boolean,
    val name: String,
    val path: String,
    val itemCount: Int,
    /** v2.1：PC 已允许手机写入（可建立双向同步）。 */
    val writable: Boolean = false,
    /** v2.1：PC 同步服务就绪。 */
    val syncReady: Boolean = false,
)

/** 目录条目（FOLDER_LIST entry 投影；flags 见 ProtocolConsts.Folder.ENTRY_FLAG_*）。 */
data class FolderEntry(
    val name: String,
    val flags: Int,
    val size: Long,
    val mtimeSec: Long,
    val thumbId: String,
) {
    val isDir: Boolean get() = (flags and com.simpletouch.protocol.ProtocolConsts.Folder.ENTRY_FLAG_DIR) != 0
    val hasThumb: Boolean get() = (flags and com.simpletouch.protocol.ProtocolConsts.Folder.ENTRY_FLAG_THUMB) != 0
    val canPreviewImage: Boolean
        get() = (flags and com.simpletouch.protocol.ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_IMAGE) != 0
    val canPreviewText: Boolean
        get() = (flags and com.simpletouch.protocol.ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_TEXT) != 0
}

/**
 * 目录列表状态（app 层 FolderController 维护；Composition 读取即订阅）。
 * [error] = ProtocolConsts.Folder.ListResult 错误码，或 [FOLDER_LIST_TIMEOUT]。
 */
data class FolderListing(
    val entries: List<FolderEntry> = emptyList(),
    val total: Int = 0,
    val startIndex: Int = 0,
    val loading: Boolean = false,
    val loadingMore: Boolean = false,
    val error: Int? = null,
    val truncated: Boolean = false,
) {
    companion object {
        /** 本地超时（8s 未收到 FOLDER_LIST）。 */
        const val FOLDER_LIST_TIMEOUT = -1
    }
}

/** 预览状态（图片/文本；loading 时其余字段为空）。 */
data class FolderPreviewInfo(
    val kind: Int,
    val fileName: String,
    val loading: Boolean = true,
    val bitmap: ImageBitmap? = null,
    val text: String? = null,
    val truncated: Boolean = false,
    val error: String? = null,
    val byteSize: Int = 0,
)

/** 下载进度投影（来自 FileTransferController 的 RECEIVE 状态；state=WAITING_ACCEPT/ACTIVE/…）。 */
data class FolderDownloadInfo(
    val name: String,
    val done: Long,
    val total: Long,
    val state: String,
)

/**
 * 文件夹端口（0.36.0）：workspace 定义、app 实现（依赖倒置）——PC 根快照/目录列表/缩略图/
 * 打开·定位·下载·预览动作。所有 rootId 均为 PC 端 32 位小写 hex；手机不持有绝对路径用于操作。
 */
interface FolderPort {
    val roots: List<FolderRoot>

    /** 已连接且对端 caps.folder（与 WidgetCapabilities 同源）。 */
    val supported: Boolean

    /** 目录状态（未请求过返回 null）。 */
    fun listing(rootId: String, path: String): FolderListing?

    /** 确保已请求目录页（startIndex=0 首次/刷新；>0 续页）；refresh=true 重置缓存。 */
    fun ensureListing(rootId: String, path: String, startIndex: Int = 0, refresh: Boolean = false)

    /** 缩略图（组合期纯缓存查询；miss 时 app 层按 5s 窗口发 REQ 拉取）。 */
    fun resolveThumb(thumbId: String): ImageBitmap?

    fun openOnPc(rootId: String, path: String)
    fun revealOnPc(rootId: String, path: String)
    fun openFolderOnPc(rootId: String, path: String)
    fun download(rootId: String, path: String)
    fun cancelDownload()
    val download: FolderDownloadInfo?

    fun requestPreview(rootId: String, path: String, kind: Int)
    fun cancelPreview()
    val preview: FolderPreviewInfo?
}
