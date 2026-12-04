package it.sixpain.blobby3

import android.content.Intent
import android.net.Uri
import android.provider.OpenableColumns
import org.libsdl.app.SDLActivity
import java.io.ByteArrayOutputStream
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

    /** \p data null: cancelled or unreadable */
    private external fun nativeBackupPicked(data: ByteArray?, name: String)

    private companion object {
        const val PICK_BACKUP = 4711
        const val MAX_BACKUP = 64 * 1024 * 1024   // Backup::MAX_SIZE
    }
}
