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
