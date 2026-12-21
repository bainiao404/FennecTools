package com.fennectools.core.transport

import com.fennectools.core.protocol.FtMessage

/** 传输类型（0.37.0 P1 抽取；RFCOMM 与局域网 TCP 共用）。 */
enum class LinkKind { BLUETOOTH, LAN }

/**
 * 一条已建立的会话链路（方案文档 §4 耦合控制）。
 * [send] 为阻塞写、线程安全（沿用既有背压语义）；关闭后调用方应丢弃该链路。
 */
interface LinkConnection {
    val kind: LinkKind

    /** 对端展示名（蓝牙设备名 / 局域网 IP:端口）。 */
    val peerLabel: String

    fun send(message: FtMessage)

    fun close()
}

/**
 * 传输端回调（RFCOMM Server / 局域网 TCP 客户端共用）。
 * 事件在传输线程触发；实现方需自行切主线程更新 UI。
 */
interface LinkListener {
    /** 链路建立；返回 false 表示上层拒绝（传输层负责关闭该链路）。 */
    fun onLinkEstablished(link: LinkConnection): Boolean

    /** 收到完整帧（已解码，含未知类型 Unknown）。 */
    fun onFrame(link: LinkConnection, seq: Int, message: FtMessage)

    /** 会话结束。error 为 null 表示对端在帧边界正常关闭。 */
    fun onLinkClosed(link: LinkConnection, error: Exception?)

    /** 监听/连接失败（蓝牙不可用、端口占用等）。 */
    fun onTransportFailed(kind: LinkKind, error: Exception)
}