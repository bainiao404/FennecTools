package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.util.Log

/**
 * M4 前台服务（connectedDevice 类型）：让 RFCOMM 监听在后台/息屏后持续存活（Android 11 API 30 适用）。
 * 会话状态由 Application 托管的 SessionController 持有，服务只做通知展示 + 进程保活：
 * - 状态经 SessionController.onStatusChanged 回调刷新通知文案
 * - 服务销毁时停止会话（系统回收兜底）；用户「停止监听」由 UI 调 SessionController.stop + stopService
 *
 * 0.33.0 麦克风：开麦期间把前台服务类型**动态追加** microphone（息屏持续采集必需）。
 * 不能在 onStartCommand 里恒定带 microphone——API 30 上以该类型启动要求 RECORD_AUDIO 已授予，
 * 未授权用户的监听流程会被 SecurityException 打断；因此只在 [setMicActive] 显式请求时追加，
 * 失败（权限被撤销/系统限制）回退 connectedDevice 并记日志（App 前台时采集仍可用）。
 */
class ConnectionService : Service() {

    private val session get() = (application as FennecToolsApp).session

    /** 当前是否处于「麦克风使用中」（决定前台服务类型组合）。 */
    @Volatile private var micActive = false

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        createChannel()
        session.onStatusChanged = { text ->
            notifyManager().notify(NOTIFICATION_ID, buildNotification(text))
        }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.hasExtra(EXTRA_MIC_ACTIVE) == true) {
            micActive = intent.getBooleanExtra(EXTRA_MIC_ACTIVE, false)
        }
        startForegroundWithTypes(buildNotification(session.status.value))
        return START_STICKY
    }

    /** 前台服务类型组合：connectedDevice（恒有）+ microphone（开麦期间）。 */
    private fun startForegroundWithTypes(notification: Notification) {
        if (Build.VERSION.SDK_INT < 29) {
            startForeground(NOTIFICATION_ID, notification)
            return
        }
        val base = ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
        val types = if (micActive) base or ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE else base
        try {
            startForeground(NOTIFICATION_ID, notification, types)
        } catch (e: Exception) {
            // API 30：microphone 类型要求 RECORD_AUDIO 已授予；34+：还需 FOREGROUND_SERVICE_MICROPHONE。
            // 失败不能连累监听服务本身 → 回退 connectedDevice（前台时麦克风仍可采集）。
            Log.w(TAG, "前台服务追加 microphone 类型失败，回退 connectedDevice: ${e.message}")
            micActive = false
            startForeground(NOTIFICATION_ID, notification, base)
        }
    }

    override fun onDestroy() {
        session.onStatusChanged = null
        // 系统回收兜底：前台服务被杀即停止监听，避免留下不可见的服务端
        session.stop()
        super.onDestroy()
    }

    private fun notifyManager() = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager

    private fun createChannel() {
        notifyManager().createNotificationChannel(
            NotificationChannel(CHANNEL_ID, "连接状态", NotificationManager.IMPORTANCE_LOW),
        )
    }

    private fun buildNotification(text: String): Notification {
        val suffix = if (micActive) " · 麦克风使用中" else ""
        return Notification.Builder(this, CHANNEL_ID)
            .setContentTitle("FennecTools")
            .setContentText(text + suffix)
            .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
            .setOngoing(true)
            .build()
    }

    companion object {
        private const val TAG = "FennecToolsSvc"
        private const val CHANNEL_ID = "connection"
        private const val NOTIFICATION_ID = 1
        private const val EXTRA_MIC_ACTIVE = "mic_active"

        /** startForegroundService：从 Activity 启动（前台交互期，不受后台启动限制）。 */
        fun start(context: Context) {
            context.startForegroundService(Intent(context, ConnectionService::class.java))
        }

        fun stop(context: Context) {
            context.stopService(Intent(context, ConnectionService::class.java))
        }

        /**
         * 0.33.0 麦克风开关：动态追加/移除 microphone 前台服务类型（重走 onStartCommand 的
         * startForeground，不改通知渠道）。仅应在服务已运行（监听中）时调用。
         */
        fun setMicActive(context: Context, active: Boolean) {
            context.startService(
                Intent(context, ConnectionService::class.java).putExtra(EXTRA_MIC_ACTIVE, active),
            )
        }
    }
}