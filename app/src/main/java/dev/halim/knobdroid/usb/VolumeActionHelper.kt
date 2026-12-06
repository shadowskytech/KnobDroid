package dev.halim.knobdroid.usb

import android.Manifest
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.SharedPreferences
import android.content.pm.PackageManager
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.widget.Toast
import androidx.core.content.ContextCompat
import androidx.core.content.edit
import dev.halim.knobdroid.AppConstants
import dev.halim.knobdroid.R
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean

object VolumeActionHelper {
    private const val TAG = "VolumeActionHelper"
    private val executor = Executors.newSingleThreadExecutor()
    private val mainHandler = Handler(Looper.getMainLooper())
    private val permissionLock = Any()
    private var pendingReceiver: BroadcastReceiver? = null

    fun applyVolume(
        context: Context,
        usbManager: UsbManager,
        sharedPreferences: SharedPreferences,
        requestedVolume: Int? = null,
        onComplete: () -> Unit = {}
    ) {
        if (ContextCompat.checkSelfPermission(context, Manifest.permission.RECORD_AUDIO) !=
            PackageManager.PERMISSION_GRANTED) {
            Log.w(TAG, "Audio permission not granted")
            onComplete()
            return
        }

        val volumePercent = requestedVolume ?: run {
            val enabled = sharedPreferences.getBoolean(AppConstants.PreferenceKeys.VOLUME_ENABLED, AppConstants.PreferenceKeys.DEFAULT_VOLUME_ENABLED)
            if (enabled) 100 else 0
        }

        if (requestedVolume != null) {
            sharedPreferences.edit { putBoolean(AppConstants.PreferenceKeys.VOLUME_ENABLED, volumePercent == 100) }
        }

        val appContext = context.applicationContext
        val device = UsbHelper.findAppleDongle(usbManager)
        if (device != null && !usbManager.hasPermission(device)) {
            requestUsbPermissionAndApply(appContext, usbManager, device, volumePercent, onComplete)
            return
        }

        executeVolumeApply(appContext, usbManager, volumePercent, onComplete)
    }

    private fun requestUsbPermissionAndApply(
        appContext: Context,
        usbManager: UsbManager,
        device: UsbDevice,
        volumePercent: Int,
        onComplete: () -> Unit,
    ) {
        val action = "${appContext.packageName}.USB_PERMISSION"
        val handled = AtomicBoolean(false)

        val receiver = object : BroadcastReceiver() {
            override fun onReceive(context: Context?, intent: Intent?) {
                if (!handled.compareAndSet(false, true)) return
                clearPendingReceiver(appContext, this)

                val granted = intent?.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false) == true
                if (granted) {
                    executeVolumeApply(appContext, usbManager, volumePercent, onComplete)
                } else {
                    Log.w(TAG, "USB permission denied")
                    showToast(appContext, appContext.getString(R.string.toast_usb_permission_denied))
                    onComplete()
                }
            }
        }

        synchronized(permissionLock) {
            pendingReceiver?.let { unregisterSafely(appContext, it) }
            ContextCompat.registerReceiver(
                appContext,
                receiver,
                IntentFilter(action),
                ContextCompat.RECEIVER_NOT_EXPORTED,
            )
            pendingReceiver = receiver
        }

        val flags = PendingIntent.FLAG_UPDATE_CURRENT or
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) PendingIntent.FLAG_MUTABLE else 0
        val permissionIntent = PendingIntent.getBroadcast(
            appContext,
            0,
            Intent(action).setPackage(appContext.packageName),
            flags,
        )
        try {
            usbManager.requestPermission(device, permissionIntent)
        } catch (e: Exception) {
            if (handled.compareAndSet(false, true)) {
                clearPendingReceiver(appContext, receiver)
            }
            Log.e(TAG, "Failed to request USB permission", e)
            showToast(appContext, appContext.getString(R.string.toast_error_prefix, e.message ?: "Unknown"))
            onComplete()
        }
    }

    private fun clearPendingReceiver(appContext: Context, receiver: BroadcastReceiver) {
        synchronized(permissionLock) {
            if (pendingReceiver === receiver) {
                pendingReceiver = null
            }
        }
        unregisterSafely(appContext, receiver)
    }

    private fun unregisterSafely(appContext: Context, receiver: BroadcastReceiver) {
        try {
            appContext.unregisterReceiver(receiver)
        } catch (_: IllegalArgumentException) {
        }
    }

    private fun executeVolumeApply(
        appContext: Context,
        usbManager: UsbManager,
        volumePercent: Int,
        onComplete: () -> Unit,
    ) {
        executor.execute {
            val result = VolumeController.execute(usbManager, volumePercent)

            mainHandler.post {
                when (result) {
                    is VolumeController.Result.Success -> {
                        Log.d(TAG, "Connected to device and applied volume: ${result.deviceName}")
                        showToast(appContext, appContext.getString(R.string.toast_volume_success))
                    }
                    is VolumeController.Result.DeviceNotFound -> {
                        Log.w(TAG, "Apple USB DAC not found")
                        showToast(appContext, appContext.getString(R.string.toast_apple_dac_not_found))
                    }
                    is VolumeController.Result.Error -> {
                        Log.e(TAG, "Error applying volume: ${result.message}")
                        showToast(appContext, appContext.getString(R.string.toast_error_prefix, result.message))
                    }
                    is VolumeController.Result.VolumeError -> {
                        Log.e(TAG, "Volume error: ${result.code}")
                        showToast(appContext, appContext.getString(R.string.toast_volume_error, result.code))
                    }
                }
                onComplete()
            }
        }
    }

    private fun showToast(context: Context, message: String) {
        Toast.makeText(context, message, Toast.LENGTH_SHORT).show()
    }
}
