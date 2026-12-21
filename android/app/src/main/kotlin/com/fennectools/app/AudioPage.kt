package com.fennectools.app

import androidx.compose.runtime.Composable
import com.fennectools.feature.audio.AudioStreamScreen
import com.fennectools.feature.audio.AudioUiState
import com.fennectools.feature.audio.MicUiState
import com.fennectools.core.protocol.Capabilities

/** S4：音频页装配（镜像输出 + 麦克风状态/权限入口）。 */
@Composable
fun AudioPage(
    caps: Capabilities,
    ui: AudioUiState,
    onToggle: (Boolean) -> Unit,
    micUi: MicUiState,
    hasMicPermission: Boolean,
    micPermissionBlocked: Boolean,
    onMicToggle: (Boolean) -> Unit,
    onRequestMicPermission: () -> Unit,
    onOpenMicSettings: () -> Unit,
) {
    AudioStreamScreen(
        caps = caps,
        connected = true,
        ui = ui,
        onToggle = onToggle,
        micUi = micUi,
        hasMicPermission = hasMicPermission,
        micPermissionBlocked = micPermissionBlocked,
        onMicToggle = onMicToggle,
        onRequestMicPermission = onRequestMicPermission,
        onOpenMicSettings = onOpenMicSettings,
    )
}