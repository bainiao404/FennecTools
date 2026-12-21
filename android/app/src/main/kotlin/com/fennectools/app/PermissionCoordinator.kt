package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.ComponentActivity
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.mutableStateOf
import androidx.core.app.ActivityCompat
import com.fennectools.core.clipboard.ClipboardItem

/** 权限申请完成后的宿主回调（MainActivity 实现）。 */
interface PermissionHost {
    fun onBluetoothGranted()
    fun onBluetoothDenied()
    fun onMicGranted(startNow: Boolean)
    fun onMicDenied(permanent: Boolean)
    fun onStorageGranted(item: ClipboardItem)
    fun onStorageDenied()
}

/**
 * S4：运行时权限协调器（自 MainActivity 抽出）。
 *
 * 收口蓝牙（API 31+）、通知（API 33+）、麦克风、API 28 存图四条申请链与
 * 麦克风权限门控状态；Activity 只保留「授予后做什么」的业务回调。
 */
class PermissionCoordinator(
    private val activity: ComponentActivity,
    private val host: PermissionHost,
) {
    /** 麦克风权限门控（音频页/自动化入口读）。 */
    val micGranted = mutableStateOf(false)

    /** 永久拒绝（不再展示系统弹窗）→ 音频页引导去应用设置。 */
    val micBlocked = mutableStateOf(false)

    private var pendingMicStart = false
    private var pendingClipboardImage: ClipboardItem? = null

    private val bluetoothLauncher = activity.registerForActivityResult(
        ActivityResultContracts.RequestPermission(),
    ) { granted ->
        if (granted) host.onBluetoothGranted() else host.onBluetoothDenied()
    }

    // 通知运行时权限：仅影响通知可见性，拒绝不阻塞监听流程
    private val notificationLauncher = activity.registerForActivityResult(
        ActivityResultContracts.RequestPermission(),
    ) { }

    private val storageLauncher = activity.registerForActivityResult(
        ActivityResultContracts.RequestPermission(),
    ) { granted ->
        val item = pendingClipboardImage
        pendingClipboardImage = null
        if (item == null) return@registerForActivityResult
        if (granted) host.onStorageGranted(item) else host.onStorageDenied()
    }

    private val micLauncher = activity.registerForActivityResult(
        ActivityResultContracts.RequestPermission(),
    ) { granted ->
        val want = pendingMicStart
        pendingMicStart = false
        if (granted) {
            micGranted.value = true
            micBlocked.value = false
            host.onMicGranted(want)
        } else {
            micGranted.value = false
            micBlocked.value =
                !activity.shouldShowRequestPermissionRationale(Manifest.permission.RECORD_AUDIO)
            host.onMicDenied(micBlocked.value)
        }
    }

    /** 启动/回前台刷新麦克风门控（从系统设置授权后返回立即生效）。 */
    fun refreshMicState() {
        val granted = hasPermission(Manifest.permission.RECORD_AUDIO)
        micGranted.value = granted
        if (granted) micBlocked.value = false
    }

    /** API 33+ 通知权限；已授予/低版本时静默返回。 */
    fun ensureNotificationPermission() {
        if (Build.VERSION.SDK_INT >= 33 && !hasPermission(Manifest.permission.POST_NOTIFICATIONS)) {
            notificationLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
    }

    /** API 31+ 蓝牙连接权限；无需申请或已授予时立即回调放行。 */
    fun ensureBluetoothPermission() {
        if (Build.VERSION.SDK_INT >= 31 &&
            !hasPermission(Manifest.permission.BLUETOOTH_CONNECT)
        ) {
            bluetoothLauncher.launch(Manifest.permission.BLUETOOTH_CONNECT)
        } else {
            host.onBluetoothGranted()
        }
    }

    /**
     * 请求麦克风权限；[startNow]=true 表示授予后立即开麦。
     * 已授予时直接回调（不重复弹系统框）。
     */
    fun requestMic(startNow: Boolean) {
        if (hasPermission(Manifest.permission.RECORD_AUDIO)) {
            micGranted.value = true
            micBlocked.value = false
            if (startNow) host.onMicGranted(true)
            return
        }
        pendingMicStart = pendingMicStart || startNow
        micLauncher.launch(Manifest.permission.RECORD_AUDIO)
    }

    /**
     * 保存剪贴板图片：API 29+ 走 MediaStore 免权限；API 28 先申请
     * WRITE_EXTERNAL_STORAGE，授予后重放待保存条目。
     */
    fun saveImage(item: ClipboardItem) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q ||
            hasPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
        ) {
            host.onStorageGranted(item)
        } else {
            pendingClipboardImage = item
            storageLauncher.launch(Manifest.permission.WRITE_EXTERNAL_STORAGE)
        }
    }

    private fun hasPermission(permission: String): Boolean =
        ActivityCompat.checkSelfPermission(activity, permission) ==
            PackageManager.PERMISSION_GRANTED
}