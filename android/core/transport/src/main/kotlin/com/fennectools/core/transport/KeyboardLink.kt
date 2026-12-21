package com.fennectools.core.transport

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.InputChannel

/**
 * Narrow process-level view of the active link used by the IME. The app writes
 * it from SessionController; feature:keyboard reads it through
 * [KeyboardLinkProvider] without depending on :app or a mutable global object.
 */
interface KeyboardLinkPort {
    var channel: InputChannel?
    var caps: Capabilities
}

/** Implemented by the Application so services can obtain [KeyboardLinkPort]. */
interface KeyboardLinkProvider {
    val keyboardLink: KeyboardLinkPort
}

/** Default state holder owned by SessionController. */
class KeyboardLinkState : KeyboardLinkPort {
    @Volatile
    override var channel: InputChannel? = null

    @Volatile
    override var caps: Capabilities =
        Capabilities(textInject = false, clipboard = false, macros = false, consumer = false)
}