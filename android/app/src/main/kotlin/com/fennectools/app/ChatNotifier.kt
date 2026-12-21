package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.Manifest
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat

/**
 * S4：消息通知（自 MainActivity 抽出）。
 *
 * 隐私约束：正文不含消息内容，仅提示有新消息；同一 peerName 生成同一通知 id，
 * 打开会话时按同一 id 取消。
 */
class ChatNotifier(
    private val context: Context,
    private val activityClass: Class<*>,
) {
    fun ensureChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return
        val manager = context.getSystemService(NotificationManager::class.java)
        manager.createNotificationChannel(
            NotificationChannel(
                CHANNEL_ID,
                "新消息",
                NotificationManager.IMPORTANCE_DEFAULT,
            ).apply { description = "收到手机消息或附件时提醒（不含正文）" },
        )
    }

    fun post(peerKey: String, peerName: String) {
        if (Build.VERSION.SDK_INT >= 33 &&
            context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) !=
            PackageManager.PERMISSION_GRANTED
        ) {
            return
        }
        ensureChannel()
        val intent = Intent(context, activityClass).apply {
            flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
            // 0.46.0：通知点击直达会话；正文仍不含消息内容
            putExtra("chat_peer_key", peerKey)
            putExtra("chat_peer_name", peerName)
        }
        val pending = PendingIntent.getActivity(
            context,
            peerName.hashCode(),
            intent,
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        val notification = NotificationCompat.Builder(context, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_launcher)
            .setContentTitle("FennecTools · $peerName")
            .setContentText("收到一条新消息")
            .setPriority(NotificationCompat.PRIORITY_DEFAULT)
            .setAutoCancel(true)
            .setContentIntent(pending)
            .build()
        NotificationManagerCompat.from(context).notify(peerName.hashCode(), notification)
    }

    fun cancel(peerName: String) {
        NotificationManagerCompat.from(context).cancel(peerName.hashCode())
    }

    private companion object {
        const val CHANNEL_ID = "chat_messages"
    }
}