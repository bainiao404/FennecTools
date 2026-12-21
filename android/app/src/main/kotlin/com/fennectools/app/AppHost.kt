package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.net.Uri
import com.fennectools.core.clipboard.ClipboardItem

/**
 * S4：Activity 侧能力端口（MainActivity 实现）。
 *
 * AppShell/页面 composable 不持有 Activity：权限、前台服务、通知、系统栏、
 * 外部 Activity 跳转等平台动作全部经本端口回调，方便壳层独立阅读与后续迁移。
 */
interface AppHost {
    /** 开始蓝牙监听（含前台服务保活）。 */
    fun onStartListening()

    /** 停止监听/局域网自动连接并停前台服务。 */
    fun onStopConnection()

    /** 麦克风开关（未授权时自动发起运行时申请）。 */
    fun onMicToggle(on: Boolean)

    /** 主动申请麦克风权限（音频页「授权」入口）。 */
    fun onRequestMicPermission()

    /** 跳系统应用详情页（麦克风永久拒绝引导）。 */
    fun onOpenMicSettings()

    /** 前台服务 microphone 类型增删（自动化/断线路径直接驱动采集状态）。 */
    fun onSetMicServiceActive(active: Boolean)

    /** 纯文本复制到手机剪贴板（文本页 PC 剪贴板卡片）。 */
    fun onCopyToPhoneClipboard(text: String)

    /** 图片保存到相册（含 API 28 权限申请与重放）。 */
    fun onSaveImage(item: ClipboardItem)

    /** 打开聊天附件（content:// 或 FileProvider）。 */
    fun onOpenAttachment(path: String)

    fun onPostChatNotification(peerKey: String, peerName: String)
    fun onCancelChatNotification(peerName: String)

    /** 系统栏三态统一驱动（浅/深主题 + 工作台沉浸 + 抽屉）。 */
    fun onApplySystemBars(dark: Boolean, workspace: Boolean, drawerOpen: Boolean)

    /** 页面绑定朝向（触摸板方案横/竖屏）。 */
    fun onLockOrientation(orientation: Int)

    /** SAF 持久化授权（同步方案新增目录时 best-effort）。 */
    fun onTakePersistableUriPermission(uri: Uri)

    fun onToast(ok: Boolean, detail: String)
}