package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

/**
 * 0.37.0 局域网已配对 PC（settings.json `lanPairs[]`）：
 * pcId=PC 稳定身份（32 位小写 hex）；token=32B 设备令牌；addresses=PC 局域网 IPv4 列表。
 */
data class LanPair(
    val pcId: String,
    val name: String,
    val addresses: List<String>,
    val port: Int,
    val token: ByteArray,
    val lastTransport: String = "lan",
    val lastUsedAt: Long = 0L,
) {
    override fun equals(other: Any?): Boolean =
        other is LanPair && other.pcId == pcId && other.name == name &&
            other.addresses == addresses && other.port == port &&
            other.token.contentEquals(token) && other.lastTransport == lastTransport &&
            other.lastUsedAt == lastUsedAt

    override fun hashCode(): Int {
        var result = pcId.hashCode()
        result = 31 * result + name.hashCode()
        result = 31 * result + addresses.hashCode()
        result = 31 * result + port
        result = 31 * result + token.contentHashCode()
        result = 31 * result + lastTransport.hashCode()
        result = 31 * result + lastUsedAt.hashCode()
        return result
    }
}