package com.fennectools.feature.workspace

/**
 * 文本组件实时同步差分（0.11.1）：比较「上次已同步的提交文本」与「当前提交文本」，
 * 输出需回删的码点数与需直注的文本段——与自研 IME 直注模式同语义
 * （提交文本逐段 TEXT 直注 + 回删逐个 KEY 退格），使手机输入框与 PC 焦点窗口保持镜像。
 *
 * 「提交文本」= 剔除 IME 组词区后的文本：组词中的拼音/候选预编辑不算输入，
 * 候选上屏后才参与差分（与 FennecToolsIme 的 commitText 时机一致）。
 * 纯 Kotlin 无 Android 依赖，JVM 单测覆盖（TextSyncDiffTest）。
 */
object TextSyncDiff {

    /**
     * 差分 [prev]（已同步）与 [now]（当前提交文本）。
     * 返回 (回删码点数, 直注文本段)：基于公共前缀/后缀求中段替换，
     * 回删数按码点计（emoji 代理对=1 个码点，与 PC 端一次退格删一个字形对齐）；
     * 删除在前、插入在后，与真实键盘「先退格再打字」的顺序一致。
     */
    fun diff(prev: String, now: String): Pair<Int, String> {
        var p = 0
        val minLen = minOf(prev.length, now.length)
        while (p < minLen && prev[p] == now[p]) p++
        var s = 0
        while (s < minLen - p && prev[prev.length - 1 - s] == now[now.length - 1 - s]) s++
        val removedEnd = prev.length - s
        val removed = if (removedEnd > p) prev.substring(p, removedEnd) else ""
        val deleted = if (removed.isEmpty()) 0 else removed.codePointCount(0, removed.length)
        val inserted = now.substring(p, now.length - s)
        return deleted to inserted
    }
}
