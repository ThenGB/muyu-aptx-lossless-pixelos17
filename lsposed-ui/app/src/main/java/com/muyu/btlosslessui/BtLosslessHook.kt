package com.muyu.btlosslessui

import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothProfile
import android.content.Context
import de.robv.android.xposed.IXposedHookLoadPackage
import de.robv.android.xposed.XC_MethodHook
import de.robv.android.xposed.XposedBridge
import de.robv.android.xposed.XposedHelpers
import de.robv.android.xposed.callbacks.XC_LoadPackage
import java.lang.reflect.Proxy

class BtLosslessHook : IXposedHookLoadPackage {

    companion object {
        private const val TAG = "[BtLosslessUI]"

        // Matches BTAV_A2DP_CODEC_INDEX_SOURCE_* in patched bt_av.h
        private const val CODEC_SBC = 0
        private const val CODEC_AAC = 1
        private const val CODEC_APTX = 2
        private const val CODEC_APTX_HD = 3
        private const val CODEC_LDAC = 4
        private const val CODEC_LC3 = 5
        private const val CODEC_OPUS = 6
        private const val CODEC_LHDCV5 = 7
        private const val CODEC_APTX_ADAPTIVE = 8

        // Matches BluetoothCodecType 40-bit CodecId
        private const val CODEC_ID_LHDCV5 = 0x4c35_053a_ffL
        private const val CODEC_ID_APTX_ADAPTIVE = 0x00ad_00d7_ffL

        // Matches BluetoothCodecConfig constants
        private const val CODEC_PRIORITY_HIGHEST = 1_000_000
        private const val SAMPLE_RATE_NONE = 0
        private const val SAMPLE_RATE_44100 = 1 shl 0
        private const val SAMPLE_RATE_48000 = 1 shl 1
        private const val SAMPLE_RATE_96000 = 1 shl 3
        private const val BITS_PER_SAMPLE_24 = 1 shl 1
        private const val CHANNEL_MODE_STEREO = 1 shl 1

        // Matches APTX_ADAPTIVE_R2_2_SUPPORT_* in a2dp_vendor_aptx_adaptive_constants.h
        private const val R2_2_MASK = 0x00003000L
        private const val R2_2_AVAILABLE = 0x00002000L

        private const val PREF_KEY_APTX_LOSSLESS = "A2dpProfileAptxLossless"
        private const val PREF_KEY_HD_AUDIO = "A2dpProfileHighQualityAudio"
    }

    override fun handleLoadPackage(lpparam: XC_LoadPackage.LoadPackageParam) {
        val pkg = lpparam.packageName
        if (pkg != "android" && pkg != "com.android.settings" && pkg != "com.android.bluetooth") {
            return
        }

        XposedBridge.log("$TAG Loaded in $pkg")
        hookBluetoothCodecClasses(lpparam.classLoader)

        if (pkg == "com.android.settings") {
            hookBluetoothDevicePreference(lpparam.classLoader)
            hookBluetoothDetailsProfilesController(lpparam.classLoader)
        }
    }

    private fun hookBluetoothCodecClasses(cl: ClassLoader) {
        try {
            val codecConfigClass = XposedHelpers.findClass(
                "android.bluetooth.BluetoothCodecConfig",
                cl
            )
            XposedHelpers.findAndHookMethod(
                codecConfigClass,
                "getCodecName",
                Int::class.javaPrimitiveType,
                object : XC_MethodHook() {
                    override fun beforeHookedMethod(param: MethodHookParam) {
                        when (param.args[0] as Int) {
                            CODEC_APTX_ADAPTIVE -> param.result = "aptX Lossless"
                            CODEC_LHDCV5 -> param.result = "LHDC V5"
                        }
                    }
                }
            )
        } catch (t: Throwable) {
            XposedBridge.log("$TAG Failed hooking BluetoothCodecConfig.getCodecName: $t")
        }

        try {
            val codecTypeClass = XposedHelpers.findClass(
                "android.bluetooth.BluetoothCodecType",
                cl
            )
            XposedHelpers.findAndHookMethod(
                codecTypeClass,
                "createFromType",
                Int::class.javaPrimitiveType,
                object : XC_MethodHook() {
                    override fun beforeHookedMethod(param: MethodHookParam) {
                        when (param.args[0] as Int) {
                            CODEC_APTX_ADAPTIVE -> {
                                param.result = XposedHelpers.newInstance(
                                    codecTypeClass,
                                    CODEC_APTX_ADAPTIVE,
                                    CODEC_ID_APTX_ADAPTIVE,
                                    "aptX Adaptive"
                                )
                            }
                            CODEC_LHDCV5 -> {
                                param.result = XposedHelpers.newInstance(
                                    codecTypeClass,
                                    CODEC_LHDCV5,
                                    CODEC_ID_LHDCV5,
                                    "LHDC V5"
                                )
                            }
                        }
                    }
                }
            )

            try {
                XposedHelpers.findAndHookMethod(
                    codecTypeClass,
                    "createFromId",
                    Long::class.javaPrimitiveType,
                    object : XC_MethodHook() {
                        override fun beforeHookedMethod(param: MethodHookParam) {
                            val id = param.args[0] as Long
                            if (id == CODEC_ID_APTX_ADAPTIVE) {
                                param.result = XposedHelpers.newInstance(
                                    codecTypeClass,
                                    CODEC_APTX_ADAPTIVE,
                                    CODEC_ID_APTX_ADAPTIVE,
                                    "aptX Adaptive"
                                )
                            }
                        }
                    }
                )
            } catch (_: NoSuchMethodError) {
                // Optional on builds without createFromId
            }
        } catch (t: Throwable) {
            XposedBridge.log("$TAG Failed hooking BluetoothCodecType: $t")
        }
    }

    /**
     * Appends live codec indicator (e.g. "aptX Lossless", "aptX Adaptive", "LDAC", "LC3")
     * right into each connected device's summary in the Bluetooth device list.
     */
    private fun hookBluetoothDevicePreference(cl: ClassLoader) {
        try {
            val prefClass = XposedHelpers.findClass(
                "com.android.settings.bluetooth.BluetoothDevicePreference",
                cl
            )
            XposedHelpers.findAndHookMethod(
                prefClass,
                "getConnectionSummary",
                object : XC_MethodHook() {
                    override fun afterHookedMethod(param: MethodHookParam) {
                        try {
                            val cachedDevice = XposedHelpers.getObjectField(param.thisObject, "mCachedDevice")
                                ?: return
                            val isConnected = XposedHelpers.callMethod(cachedDevice, "isConnected") as? Boolean
                                ?: false
                            if (!isConnected) return

                            val localBtManager = XposedHelpers.getObjectField(param.thisObject, "mLocalBtManager")
                                ?: return
                            val badge = resolveActiveCodecBadge(cachedDevice, localBtManager) ?: return

                            val orig = (param.result as? String)?.trim().orEmpty()
                            if (orig.contains(badge)) return

                            param.result = if (orig.isEmpty()) badge else "$orig • $badge"
                        } catch (t: Throwable) {
                            XposedBridge.log("$TAG Error in getConnectionSummary hook: $t")
                        }
                    }
                }
            )
        } catch (t: Throwable) {
            XposedBridge.log("$TAG Failed hooking BluetoothDevicePreference: $t")
        }
    }

    /**
     * Adds a dedicated per-device "aptX Lossless" toggle switch right alongside
     * "LE Audio (LC3)" and "HD Audio" in Bluetooth device details (including dual-mode earbuds).
     */
    private fun hookBluetoothDetailsProfilesController(cl: ClassLoader) {
        try {
            val ctrlClass = XposedHelpers.findClass(
                "com.android.settings.bluetooth.BluetoothDetailsProfilesController",
                cl
            )
            XposedHelpers.findAndHookMethod(
                ctrlClass,
                "refreshUi",
                object : XC_MethodHook() {
                    override fun afterHookedMethod(param: MethodHookParam) {
                        try {
                            updateDetailsControllerUi(param.thisObject, cl)
                        } catch (t: Throwable) {
                            XposedBridge.log("$TAG Error in refreshUi hook: $t")
                        }
                    }
                }
            )
        } catch (t: Throwable) {
            XposedBridge.log("$TAG Failed hooking BluetoothDetailsProfilesController: $t")
        }
    }

    private fun updateDetailsControllerUi(controller: Any, cl: ClassLoader) {
        val profilesContainer = XposedHelpers.getObjectField(controller, "mProfilesContainer") ?: return
        val profileManager = XposedHelpers.getObjectField(controller, "mProfileManager") ?: return
        val cachedDevice = XposedHelpers.getObjectField(controller, "mCachedDevice") ?: return
        val manager = XposedHelpers.getObjectField(controller, "mManager")
        val cachedDeviceGroup = XposedHelpers.getObjectField(controller, "mCachedDeviceGroup") as? Collection<*>

        // 1. Clarify LE Audio toggle label as "LE Audio (LC3)"
        val leAudioProfile = XposedHelpers.callMethod(profileManager, "getLeAudioProfile")
        if (leAudioProfile != null) {
            val leKey = leAudioProfile.toString()
            val lePref = XposedHelpers.callMethod(profilesContainer, "findPreference", leKey)
            if (lePref != null) {
                XposedHelpers.callMethod(lePref, "setTitle", "LE Audio (LC3)")
            }
        }

        // 2. Locate A2DP profile & target classic BluetoothDevice (works for dual-mode earbuds!)
        val a2dpProfile = XposedHelpers.callMethod(profileManager, "getA2dpProfile") ?: return
        val a2dpService = getA2dpService(a2dpProfile) ?: return
        val targetDevice = findA2dpDevice(cachedDevice, cachedDeviceGroup, a2dpService) ?: return

        val codecStatus = getCodecStatusSafe(a2dpService, targetDevice)
        val currentConfig = codecStatus?.let { XposedHelpers.callMethod(it, "getCodecConfig") }
        val selectableList = codecStatus?.let { getSelectableCodecs(it) }.orEmpty()

        val aptxAdaptiveCap = selectableList.firstOrNull { getCodecTypeSafe(it) == CODEC_APTX_ADAPTIVE }
        val currentType = currentConfig?.let { getCodecTypeSafe(it) } ?: -1
        val isAptxActive = (currentType == CODEC_APTX_ADAPTIVE)
        val supportsAptxAdaptive = (aptxAdaptiveCap != null) || isAptxActive

        // Also show friendly HD Audio label when present
        val hdPref = XposedHelpers.callMethod(profilesContainer, "findPreference", PREF_KEY_HD_AUDIO)
        if (hdPref != null && currentConfig != null) {
            val codecLabel = formatCodecName(currentConfig)
            XposedHelpers.callMethod(hdPref, "setTitle", "HD Audio: $codecLabel")
        }

        val existingPref = XposedHelpers.callMethod(profilesContainer, "findPreference", PREF_KEY_APTX_LOSSLESS)

        // If LE Audio is currently connected on a dual-mode device, A2DP codec status may be null until LE Audio is off.
        // Still show the aptX Lossless toggle if the device previously supported A2DP or has LE Audio enabled!
        val leConnected = isLeAudioConnected(cachedDevice, cachedDeviceGroup, leAudioProfile)
        val shouldShowToggle = supportsAptxAdaptive || (leConnected && a2dpProfile != null)

        if (!shouldShowToggle) {
            if (existingPref != null) {
                XposedHelpers.callMethod(profilesContainer, "removePreference", existingPref)
            }
            return
        }

        val r22Capable = if (currentConfig != null && isAptxActive) {
            isR22Lossless(currentConfig)
        } else if (aptxAdaptiveCap != null) {
            val sr = (XposedHelpers.callMethod(aptxAdaptiveCap, "getSampleRate") as? Int) ?: 0
            (sr and SAMPLE_RATE_44100) != 0
        } else {
            true
        }

        val prefContext = XposedHelpers.callMethod(profilesContainer, "getContext") as Context
        val switchPref = existingPref ?: createSwitchPreference(cl, prefContext).also { sp ->
            XposedHelpers.callMethod(sp, "setKey", PREF_KEY_APTX_LOSSLESS)
            XposedHelpers.callMethod(sp, "setOrder", 15)
            XposedHelpers.callMethod(profilesContainer, "addPreference", sp)
        }

        val title = if (r22Capable) "aptX Lossless" else "aptX Adaptive"
        val summary = when {
            isAptxActive && currentConfig != null -> {
                val srStr = sampleRateToString(currentConfig)
                val modeStr = if (isR22Lossless(currentConfig) &&
                    ((XposedHelpers.callMethod(currentConfig, "getSampleRate") as? Int) == SAMPLE_RATE_44100)
                ) {
                    "24-bit Lossless"
                } else {
                    "24-bit Adaptive"
                }
                "Active • $srStr $modeStr"
            }
            leConnected -> "Off (LE Audio LC3 active) • Tap to switch to aptX Lossless"
            else -> "Enable Snapdragon Sound $title (A2DP)"
        }

        XposedHelpers.callMethod(switchPref, "setTitle", title)
        XposedHelpers.callMethod(switchPref, "setSummary", summary)
        XposedHelpers.callMethod(switchPref, "setChecked", isAptxActive)
        XposedHelpers.callMethod(switchPref, "setVisible", true)
        XposedHelpers.callMethod(switchPref, "setEnabled", true)

        // Hook click listener via dynamic proxy on androidx.preference.Preference$OnPreferenceClickListener
        val listenerIf = XposedHelpers.findClass(
            "androidx.preference.Preference\$OnPreferenceClickListener",
            cl
        )
        val proxy = Proxy.newProxyInstance(cl, arrayOf(listenerIf)) { _, method, args ->
            if (method.name == "onPreferenceClick") {
                try {
                    val clicked = args[0]
                    val enable = XposedHelpers.callMethod(clicked, "isChecked") as Boolean
                    if (enable) {
                        // Disable LE Audio if active on dual-mode device so A2DP aptX Lossless activates
                        if (leConnected && manager != null && cachedDeviceGroup != null) {
                            disableLeAudioSafe(cl, manager, cachedDeviceGroup)
                        }
                        selectAptxLosslessCodec(cl, a2dpService, targetDevice, r22Capable)
                    } else {
                        selectFallbackCodec(cl, a2dpService, targetDevice, selectableList)
                    }
                } catch (t: Throwable) {
                    XposedBridge.log("$TAG Error toggling aptX Lossless: $t")
                }
                true
            } else {
                false
            }
        }
        XposedHelpers.callMethod(switchPref, "setOnPreferenceClickListener", proxy)
        XposedHelpers.callMethod(profilesContainer, "setVisible", true)
    }

    private fun createSwitchPreference(cl: ClassLoader, context: Context): Any {
        val cls = XposedHelpers.findClass("androidx.preference.SwitchPreferenceCompat", cl)
        return XposedHelpers.newInstance(cls, context)
    }

    private fun disableLeAudioSafe(cl: ClassLoader, manager: Any, cachedDeviceGroup: Collection<*>) {
        try {
            val utilsClass = XposedHelpers.findClass("com.android.settings.bluetooth.Utils", cl)
            val list = ArrayList<Any?>(cachedDeviceGroup)
            XposedHelpers.callStaticMethod(utilsClass, "setLeAudioEnabled", manager, list, false)
            XposedBridge.log("$TAG Disabled LE Audio to activate A2DP aptX Lossless")
        } catch (t: Throwable) {
            XposedBridge.log("$TAG Could not disable LE Audio via Utils: $t")
        }
    }

    private fun selectAptxLosslessCodec(
        cl: ClassLoader,
        a2dpService: Any,
        device: BluetoothDevice,
        preferLossless44k: Boolean
    ) {
        val sampleRate = if (preferLossless44k) SAMPLE_RATE_44100 else SAMPLE_RATE_NONE
        val cfg = buildCodecConfig(
            cl = cl,
            codecType = CODEC_APTX_ADAPTIVE,
            codecId = CODEC_ID_APTX_ADAPTIVE,
            codecName = "aptX Adaptive",
            sampleRate = sampleRate,
            bitsPerSample = BITS_PER_SAMPLE_24,
            channelMode = CHANNEL_MODE_STEREO
        )
        XposedHelpers.callMethod(a2dpService, "setCodecConfigPreference", device, cfg)
        XposedBridge.log("$TAG Requested aptX Adaptive/Lossless on ${device.address} (sr=$sampleRate)")
    }

    private fun selectFallbackCodec(
        cl: ClassLoader,
        a2dpService: Any,
        device: BluetoothDevice,
        selectableList: List<Any>
    ) {
        val preferenceOrder = listOf(CODEC_LDAC, CODEC_LHDCV5, CODEC_APTX_HD, CODEC_APTX, CODEC_AAC, CODEC_SBC)
        val chosenType = preferenceOrder.firstOrNull { wanted ->
            selectableList.any { getCodecTypeSafe(it) == wanted }
        } ?: CODEC_AAC

        val cfg = buildCodecConfig(
            cl = cl,
            codecType = chosenType,
            codecId = -1L,
            codecName = null,
            sampleRate = SAMPLE_RATE_NONE,
            bitsPerSample = 0,
            channelMode = 0
        )
        XposedHelpers.callMethod(a2dpService, "setCodecConfigPreference", device, cfg)
        XposedBridge.log("$TAG Switched off aptX Lossless -> fallback codecType=$chosenType on ${device.address}")
    }

    private fun buildCodecConfig(
        cl: ClassLoader,
        codecType: Int,
        codecId: Long,
        codecName: String?,
        sampleRate: Int,
        bitsPerSample: Int,
        channelMode: Int
    ): Any {
        val cfgClass = XposedHelpers.findClass("android.bluetooth.BluetoothCodecConfig", cl)
        val typeClass = XposedHelpers.findClass("android.bluetooth.BluetoothCodecType", cl)
        val typeObj = if (codecId > 0 && codecName != null) {
            XposedHelpers.newInstance(typeClass, codecType, codecId, codecName)
        } else {
            XposedHelpers.callStaticMethod(typeClass, "createFromType", codecType)
        }
        return XposedHelpers.newInstance(
            cfgClass,
            typeObj,
            CODEC_PRIORITY_HIGHEST,
            sampleRate,
            bitsPerSample,
            channelMode,
            0L,
            0L,
            0L,
            0L
        )
    }

    private fun resolveActiveCodecBadge(cachedDevice: Any, localBtManager: Any): String? {
        val profileManager = XposedHelpers.callMethod(localBtManager, "getProfileManager") ?: return null
        val device = XposedHelpers.callMethod(cachedDevice, "getDevice") as? BluetoothDevice ?: return null

        // Check A2DP first
        val a2dpProfile = XposedHelpers.callMethod(profileManager, "getA2dpProfile")
        if (a2dpProfile != null) {
            val a2dpService = getA2dpService(a2dpProfile)
            if (a2dpService != null) {
                val state = getConnectionStateSafe(a2dpService, device)
                if (state == BluetoothProfile.STATE_CONNECTED) {
                    val status = getCodecStatusSafe(a2dpService, device)
                    val cfg = status?.let { XposedHelpers.callMethod(it, "getCodecConfig") }
                    if (cfg != null) {
                        return formatCodecName(cfg)
                    }
                }
            }
        }

        // Check LE Audio (LC3)
        val leAudioProfile = XposedHelpers.callMethod(profileManager, "getLeAudioProfile")
        if (leAudioProfile != null) {
            val leState = (XposedHelpers.callMethod(leAudioProfile, "getConnectionStatus", device) as? Int)
                ?: BluetoothProfile.STATE_DISCONNECTED
            if (leState == BluetoothProfile.STATE_CONNECTED) {
                return "LC3"
            }
        }

        return null
    }

    private fun formatCodecName(codecConfig: Any): String {
        val type = getCodecTypeSafe(codecConfig)
        return when (type) {
            CODEC_APTX_ADAPTIVE -> {
                val sr = (XposedHelpers.callMethod(codecConfig, "getSampleRate") as? Int) ?: 0
                if (isR22Lossless(codecConfig) && sr == SAMPLE_RATE_44100) {
                    "aptX Lossless"
                } else if (sr == SAMPLE_RATE_96000) {
                    "aptX Adaptive 96kHz"
                } else {
                    "aptX Adaptive"
                }
            }
            CODEC_LHDCV5 -> "LHDC V5"
            CODEC_OPUS -> "Opus"
            CODEC_LC3 -> "LC3"
            CODEC_LDAC -> "LDAC"
            CODEC_APTX_HD -> "aptX HD"
            CODEC_APTX -> "aptX"
            CODEC_AAC -> "AAC"
            CODEC_SBC -> "SBC"
            else -> {
                val ext = XposedHelpers.callMethod(codecConfig, "getExtendedCodecType")
                ext?.let { XposedHelpers.callMethod(it, "getCodecName") as? String } ?: "HD Audio"
            }
        }
    }

    private fun sampleRateToString(codecConfig: Any): String {
        return when ((XposedHelpers.callMethod(codecConfig, "getSampleRate") as? Int) ?: 0) {
            SAMPLE_RATE_44100 -> "44.1 kHz"
            SAMPLE_RATE_48000 -> "48 kHz"
            SAMPLE_RATE_96000 -> "96 kHz"
            else -> "Auto"
        }
    }

    private fun isR22Lossless(codecConfig: Any): Boolean {
        val spec3 = (XposedHelpers.callMethod(codecConfig, "getCodecSpecific3") as? Long) ?: 0L
        return (spec3 and R2_2_MASK) == R2_2_AVAILABLE
    }

    private fun getCodecTypeSafe(codecConfig: Any): Int {
        return try {
            XposedHelpers.callMethod(codecConfig, "getCodecType") as Int
        } catch (_: Throwable) {
            -1
        }
    }

    private fun getA2dpService(a2dpProfile: Any): Any? {
        return try {
            XposedHelpers.getObjectField(a2dpProfile, "mService")
        } catch (_: Throwable) {
            null
        }
    }

    private fun getConnectionStateSafe(service: Any, device: BluetoothDevice): Int {
        return try {
            XposedHelpers.callMethod(service, "getConnectionState", device) as Int
        } catch (_: Throwable) {
            BluetoothProfile.STATE_DISCONNECTED
        }
    }

    private fun getCodecStatusSafe(a2dpService: Any, device: BluetoothDevice): Any? {
        return try {
            XposedHelpers.callMethod(a2dpService, "getCodecStatus", device)
        } catch (_: Throwable) {
            null
        }
    }

    private fun getSelectableCodecs(codecStatus: Any): List<Any> {
        return try {
            @Suppress("UNCHECKED_CAST")
            (XposedHelpers.callMethod(codecStatus, "getCodecsSelectableCapabilities") as? List<Any>)
                .orEmpty()
        } catch (_: Throwable) {
            emptyList()
        }
    }

    private fun findA2dpDevice(
        primaryCached: Any,
        group: Collection<*>?,
        a2dpService: Any
    ): BluetoothDevice? {
        val candidates = LinkedHashSet<BluetoothDevice>()
        (XposedHelpers.callMethod(primaryCached, "getDevice") as? BluetoothDevice)?.let {
            candidates.add(it)
        }
        group?.forEach { item ->
            if (item != null) {
                (XposedHelpers.callMethod(item, "getDevice") as? BluetoothDevice)?.let {
                    candidates.add(it)
                }
            }
        }
        // Prefer the member that is currently connected on A2DP
        return candidates.firstOrNull { getConnectionStateSafe(a2dpService, it) == BluetoothProfile.STATE_CONNECTED }
            ?: candidates.firstOrNull()
    }

    private fun isLeAudioConnected(
        primaryCached: Any,
        group: Collection<*>?,
        leAudioProfile: Any?
    ): Boolean {
        if (leAudioProfile == null) return false
        val items = ArrayList<Any>()
        items.add(primaryCached)
        group?.filterNotNull()?.let { items.addAll(it) }
        return items.any { item ->
            val dev = XposedHelpers.callMethod(item, "getDevice") as? BluetoothDevice ?: return@any false
            val st = (XposedHelpers.callMethod(leAudioProfile, "getConnectionStatus", dev) as? Int)
                ?: BluetoothProfile.STATE_DISCONNECTED
            st == BluetoothProfile.STATE_CONNECTED
        }
    }
}
