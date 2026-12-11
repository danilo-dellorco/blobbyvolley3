package it.sixpain.blobby3

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageInstaller
import android.net.Uri
import android.net.wifi.WifiManager
import android.os.Build
import android.os.Bundle
import android.provider.OpenableColumns
import org.libsdl.app.SDLActivity
import java.io.ByteArrayOutputStream
import java.io.File
import java.net.HttpURLConnection
import java.net.URL

class Blobby : SDLActivity() {

    // PhysFS is linked into libblobby.so
    override fun getLibraries(): Array<String> = arrayOf("SDL2", "blobby")

    /** Called by the engine (Backup.cpp): the system file picker for a backup zip. */
    @Suppress("unused")
    fun pickBackup(): Boolean {
        runOnUiThread {
            val intent = Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE)
                .setType("*/*")
                .putExtra(Intent.EXTRA_MIME_TYPES, arrayOf("application/zip", "application/x-zip-compressed", "application/octet-stream"))
            try {
                @Suppress("DEPRECATION")
                startActivityForResult(intent, PICK_BACKUP)
            } catch (e: Exception) {
                nativeBackupPicked(null, "")
            }
        }
        return true
    }

    @Deprecated("SDLActivity is not an androidx activity")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (requestCode != PICK_BACKUP) {
            @Suppress("DEPRECATION")
            super.onActivityResult(requestCode, resultCode, data)
            return
        }
        val uri = data?.data
        if (resultCode != RESULT_OK || uri == null) {
            nativeBackupPicked(null, "")
            return
        }
        val bytes = try { read(uri) } catch (e: Exception) { null }
        nativeBackupPicked(bytes, displayName(uri))
    }

    private fun read(uri: Uri): ByteArray? {
        contentResolver.openInputStream(uri)?.use { input ->
            val out = ByteArrayOutputStream()
            val buf = ByteArray(65536)
            while (true) {
                val n = input.read(buf)
                if (n < 0) break
                out.write(buf, 0, n)
                if (out.size() > MAX_BACKUP) return null
            }
            return out.toByteArray()
        }
        return null
    }

    private fun displayName(uri: Uri): String = try {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) else null
        } ?: ""
    } catch (e: Exception) {
        ""
    }

    /** Called by the engine (UpdateChecker.cpp) on a background thread. */
    @Suppress("unused")
    fun fetchHttps(urlString: String): String? {
        var conn: HttpURLConnection? = null
        return try {
            conn = (URL(urlString).openConnection() as HttpURLConnection).apply {
                requestMethod = "GET"
                connectTimeout = 5000
                readTimeout = 5000
                setRequestProperty("Accept", "application/vnd.github+json")
                setRequestProperty("User-Agent", "BlobbyVolley3")
            }
            if (conn.responseCode == HttpURLConnection.HTTP_OK) {
                conn.inputStream.bufferedReader().use { it.readText() }
            } else {
                null
            }
        } catch (_: Exception) {
            null
        } finally {
            conn?.disconnect()
        }
    }

    // --- in-app update (UpdateChecker.cpp): download the APK, then the system installer ---

    @Volatile private var installing = false

    /** the PackageInstaller session's answers: the confirmation to show, success or failure */
    private val installReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            when (intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)) {
                PackageInstaller.STATUS_PENDING_USER_ACTION -> {
                    val confirm: Intent? = if (Build.VERSION.SDK_INT >= 33)
                        intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent::class.java)
                    else
                        @Suppress("DEPRECATION") intent.getParcelableExtra(Intent.EXTRA_INTENT)
                    if (confirm == null) {
                        installFailed()
                        return
                    }
                    try {
                        startActivity(confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                    } catch (e: Exception) {
                        installFailed()
                    }
                }
                // the new APK replaces this process: nothing more to do
                PackageInstaller.STATUS_SUCCESS -> {}
                // cancelled by the player, or the install failed
                else -> installFailed()
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val filter = IntentFilter(ACTION_INSTALL_STATUS)
        if (Build.VERSION.SDK_INT >= 33)
            registerReceiver(installReceiver, filter, RECEIVER_NOT_EXPORTED)
        else
            registerReceiver(installReceiver, filter)
    }

    private var wifiLock: WifiManager.WifiLock? = null
    private var multicastLock: WifiManager.MulticastLock? = null

    /** A LAN match open (from LanSession): the Wi-Fi kept out of power save.
     *  In power save the router holds the packets for the phone until it
     *  wakes and drops what does not fit: the guest lost about a third of the
     *  host's steps (the match at a few fps). */
    @Suppress("DEPRECATION")
    fun setLanWifi(on: Boolean): Boolean = try {
        if (on) {
            if (wifiLock == null) {
                val wifi = applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager
                val mode = if (Build.VERSION.SDK_INT >= 29) WifiManager.WIFI_MODE_FULL_LOW_LATENCY
                           else WifiManager.WIFI_MODE_FULL_HIGH_PERF
                wifiLock = wifi.createWifiLock(mode, "blobby:lan").apply {
                    setReferenceCounted(false)
                    acquire()
                }
                // the broadcasts too: the search of a PC for the match opened here
                multicastLock = wifi.createMulticastLock("blobby:lan").apply {
                    setReferenceCounted(false)
                    acquire()
                }
            }
        } else {
            wifiLock?.let { if (it.isHeld) it.release() }
            wifiLock = null
            multicastLock?.let { if (it.isHeld) it.release() }
            multicastLock = null
        }
        true
    } catch (_: Exception) {
        false
    }

    override fun onDestroy() {
        setLanWifi(false)
        try { unregisterReceiver(installReceiver) } catch (_: Exception) {}
        super.onDestroy()
    }

    private fun installFailed() {
        installing = false
        nativeUpdateFailed()
    }

    /** Called by the engine (UpdateChecker.cpp): downloads \p urlString and installs it. */
    @Suppress("unused")
    fun installUpdate(urlString: String): Boolean {
        if (installing) return true
        installing = true
        Thread {
            val ok = try { downloadAndInstall(urlString) } catch (_: Exception) { false }
            if (!ok) installFailed()
        }.start()
        return true
    }

    private fun downloadAndInstall(urlString: String): Boolean {
        val apk = File(cacheDir, "update.apk")
        // GitHub answers with a redirect to its file host (https to https: followed)
        val conn = (URL(urlString).openConnection() as HttpURLConnection).apply {
            connectTimeout = 10000
            readTimeout = 30000
            setRequestProperty("User-Agent", "BlobbyVolley3")
        }
        try {
            if (conn.responseCode != HttpURLConnection.HTTP_OK) return false
            val total = conn.contentLengthLong
            var got = 0L
            conn.inputStream.use { input ->
                apk.outputStream().use { out ->
                    val buf = ByteArray(65536)
                    var lastReport = 0L
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        out.write(buf, 0, n)
                        got += n
                        if (got - lastReport >= 256 * 1024) {
                            lastReport = got
                            nativeUpdateProgress(got, total)
                        }
                    }
                }
            }
            if (total > 0 && got != total) return false
            nativeUpdateProgress(got, got)
        } finally {
            conn.disconnect()
        }

        // a PackageInstaller session: no FileProvider, the system asks to confirm
        // (and, the first time, to allow installs from this app)
        val installer = packageManager.packageInstaller
        val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
        params.setAppPackageName(packageName)
        val id = installer.createSession(params)
        installer.openSession(id).use { session ->
            apk.inputStream().use { input ->
                session.openWrite("base.apk", 0, apk.length()).use { out ->
                    input.copyTo(out)
                    session.fsync(out)
                }
            }
            val status = Intent(ACTION_INSTALL_STATUS).setPackage(packageName)
            val flags = PendingIntent.FLAG_UPDATE_CURRENT or
                (if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0)
            val pending = PendingIntent.getBroadcast(this, id, status, flags)
            session.commit(pending.intentSender)
        }
        return true
    }

    /** \p data null: cancelled or unreadable */
    private external fun nativeBackupPicked(data: ByteArray?, name: String)
    /** the update download: \p got bytes of \p total (-1 if unknown) */
    private external fun nativeUpdateProgress(got: Long, total: Long)
    /** the update download or install failed, or the player cancelled it */
    private external fun nativeUpdateFailed()

    private companion object {
        const val PICK_BACKUP = 4711
        const val MAX_BACKUP = 64 * 1024 * 1024   // Backup::MAX_SIZE
        const val ACTION_INSTALL_STATUS = "it.sixpain.blobby3.INSTALL_STATUS"
    }
}
