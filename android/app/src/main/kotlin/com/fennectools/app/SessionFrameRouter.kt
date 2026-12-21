package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import kotlin.reflect.KClass

/**
 * S1：会话帧路由。把 `SessionController.onFrame` 的 180 行 `when` 改为按类型注册；
 * 未注册类型显式忽略（等价旧代码的 `else -> Unit`，含仅手机→PC 方向的消息）。
 *
 * 注册顺序即匹配优先级；同一类型只应注册一次。路由只在链路读线程调用（无锁）。
 */
class SessionFrameRouter {
    private val routes = ArrayList<Pair<Set<KClass<out FtMessage>>, (LinkConnection, FtMessage) -> Unit>>()

    fun on(
        vararg types: KClass<out FtMessage>,
        handler: (LinkConnection, FtMessage) -> Unit,
    ) {
        routes += types.toSet() to handler
    }

    /** 返回 true 表示已消费；false 表示未知/无需处理（调用方静默忽略）。 */
    fun dispatch(link: LinkConnection, message: FtMessage): Boolean {
        for ((types, handler) in routes) {
            if (message::class in types) {
                handler(link, message)
                return true
            }
        }
        return false
    }
}

/** 会话结束原因（带用户可见文案，供各域 abort/提示复用）。 */
enum class SessionCloseReason(val userMessage: String) {
    /** 新链路接管旧链路（蓝牙↔局域网切换）。 */
    TRANSPORT_SWITCH("切换连接通道"),

    /** 链路意外断开/对端关闭。 */
    LINK_LOST("连接断开"),

    /** 用户主动停止监听。 */
    USER_STOP("已停止"),
}

/**
 * S1：会话生命周期参与者。每个业务域在 [onSessionDown] 收尾自己的状态，
 * 新增协议域 = 新增一个 participant（路由 + 清理一处注册）。
 */
interface SessionParticipant {
    /** 会话结束（断线/切换/用户停止）；实现方必须幂等。 */
    fun onSessionDown(reason: SessionCloseReason) {}

    /** 注册本域接收的帧类型。 */
    fun registerRoutes(router: SessionFrameRouter) {}
}