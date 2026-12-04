/*=============================================================================
Blobby Volley 3 - export and import of the user data (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "Backup.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <initializer_list>
#include <mutex>
#include <cstdlib>
#include <ctime>

#include <physfs.h>
#include <SDL.h>
#if defined(__ANDROID__)
#include <jni.h>
#endif

#include "tinyxml2.h"

#include "Global.h"
#include "MatchHistory.h"
#include "PlatformFiles.h"
#include "Zip.h"

namespace Backup
{

namespace
{
	const char* const PREFIX = "blobby3-backup-";
	const char* const SETTINGS[] = {"config.xml", "inputconfig.xml"};
	const char* const KEPT_DIR = "backup_before_import";

	bool gExit = false;

	// the file picker answers on the UI thread
	std::mutex gPickMutex;
	Pick gPick = Pick::NONE;
	std::vector<uint8_t> gPickData;
	std::string gPickName;

	bool endsWith(const std::string& s, const std::string& end)
	{
		return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
	}

	std::string trimSeparator(std::string dir)
	{
		while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\'))
			dir.pop_back();
		return dir;
	}

	/// a plain file name: no folders, no "..", nothing hidden
	bool safeName(const std::string& name, std::initializer_list<const char*> extensions)
	{
		if (name.empty() || name.size() > 128 || name[0] == '.')
			return false;
		for (char c : name)
			if (!(std::isalnum((unsigned char)c) || c == '.' || c == '_' || c == '-'))
				return false;
		for (const char* ext : extensions)
			if (endsWith(name, ext))
				return true;
		return false;
	}

	bool inWriteDir(const std::string& name)
	{
		const char* real = PHYSFS_getRealDir(name.c_str());
		const char* write = PHYSFS_getWriteDir();
		return real && write && trimSeparator(real) == trimSeparator(write);
	}

	bool readWriteDir(const std::string& name, std::vector<uint8_t>& data)
	{
		if (!inWriteDir(name))
			return false;
		PHYSFS_File* f = PHYSFS_openRead(name.c_str());
		if (!f)
			return false;
		const PHYSFS_sint64 len = PHYSFS_fileLength(f);
		bool ok = len >= 0 && (std::size_t)len <= MAX_SIZE;
		if (ok)
		{
			data.resize((std::size_t)len);
			ok = PHYSFS_readBytes(f, data.data(), (PHYSFS_uint64)len) == len;
		}
		PHYSFS_close(f);
		return ok;
	}

	bool writeWriteDir(const std::string& name, const std::vector<uint8_t>& data)
	{
		PHYSFS_File* f = PHYSFS_openWrite(name.c_str());
		if (!f)
			return false;
		const bool ok = PHYSFS_writeBytes(f, data.data(), data.size()) == (PHYSFS_sint64)data.size();
		return PHYSFS_close(f) != 0 && ok;
	}

	bool validSettings(const std::vector<uint8_t>& data)
	{
		tinyxml2::XMLDocument doc;
		return doc.Parse(reinterpret_cast<const char*>(data.data()), data.size()) == tinyxml2::XML_SUCCESS
		       && doc.FirstChildElement("userconfig") != nullptr;
	}

	const char* platform()
	{
#if defined(__ANDROID__)
		return "android";
#elif defined(_WIN32)
		return "windows";
#elif defined(__linux__)
		return "linux";
#else
		return "other";
#endif
	}

	std::vector<uint8_t> bytes(const std::string& s)
	{
		return std::vector<uint8_t>(s.begin(), s.end());
	}

	/// folder for the zips written as plain files ("" if there is none)
	std::string localDir()
	{
#if defined(__ANDROID__)
		// a shell binary (blobby-abilitytest) has no Java side
		if (!SDL_AndroidGetJNIEnv())
			return "";
		const char* ext = SDL_AndroidGetExternalStoragePath();
		if (!ext)
			return "";
		const std::string dir = trimSeparator(ext) + "/backup/";
		PlatformFiles::makeDir(dir);
		return dir;
#else
		return PlatformFiles::documentsDir();
#endif
	}

	bool readFile(const std::string& path, std::vector<uint8_t>& data)
	{
		FILE* f = PlatformFiles::open(path, "rb");
		if (!f)
			return false;
		data.clear();
		uint8_t buf[65536];
		std::size_t n;
		bool ok = true;
		while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
		{
			data.insert(data.end(), buf, buf + n);
			if (data.size() > MAX_SIZE)
			{
				ok = false;
				break;
			}
		}
		std::fclose(f);
		return ok;
	}

	bool writeFile(const std::string& path, const std::vector<uint8_t>& data)
	{
		FILE* f = PlatformFiles::open(path, "wb");
		if (!f)
			return false;
		const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
		return std::fclose(f) == 0 && ok;
	}

#if defined(__ANDROID__)
	// MediaStore through JNI: the activity is the stock SDLActivity, so no
	// Java code of our own is needed for this
	const char* const RELATIVE_PATH = "Download/Blobby/";

	bool failed(JNIEnv* env)
	{
		if (!env->ExceptionCheck())
			return false;
		env->ExceptionClear();
		return true;
	}

	/// a local reference frame: every local reference made inside goes with it
	struct Frame
	{
		JNIEnv* env;
		bool ok;
		Frame() : env((JNIEnv*)SDL_AndroidGetJNIEnv()), ok(env && env->PushLocalFrame(64) == 0) {}
		~Frame()
		{
			if (ok)
			{
				failed(env);
				env->PopLocalFrame(nullptr);
			}
		}
	};

	int sdkInt(JNIEnv* env)
	{
		jclass v = env->FindClass("android/os/Build$VERSION");
		if (failed(env) || !v)
			return 0;
		jfieldID f = env->GetStaticFieldID(v, "SDK_INT", "I");
		if (failed(env) || !f)
			return 0;
		return env->GetStaticIntField(v, f);
	}

	jobject contentResolver(JNIEnv* env)
	{
		jobject activity = (jobject)SDL_AndroidGetActivity();
		if (!activity)
			return nullptr;
		jclass c = env->GetObjectClass(activity);
		jmethodID m = env->GetMethodID(c, "getContentResolver", "()Landroid/content/ContentResolver;");
		if (failed(env) || !m)
			return nullptr;
		jobject r = env->CallObjectMethod(activity, m);
		return failed(env) ? nullptr : r;
	}

	jobject downloads(JNIEnv* env)
	{
		jclass c = env->FindClass("android/provider/MediaStore$Downloads");
		if (failed(env) || !c)
			return nullptr;
		jfieldID f = env->GetStaticFieldID(c, "EXTERNAL_CONTENT_URI", "Landroid/net/Uri;");
		if (failed(env) || !f)
			return nullptr;
		jobject uri = env->GetStaticObjectField(c, f);
		return failed(env) ? nullptr : uri;
	}

	bool mediaStore(JNIEnv* env)
	{
		return sdkInt(env) >= 29;
	}

	bool mediaSave(const std::string& name, const std::vector<uint8_t>& zip)
	{
		Frame fr;
		JNIEnv* env = fr.env;
		if (!fr.ok || !mediaStore(env))
			return false;
		jobject cr = contentResolver(env);
		jobject coll = downloads(env);
		jclass cvClass = env->FindClass("android/content/ContentValues");
		if (failed(env) || !cr || !coll || !cvClass)
			return false;
		jmethodID ctor = env->GetMethodID(cvClass, "<init>", "()V");
		jmethodID put = env->GetMethodID(cvClass, "put", "(Ljava/lang/String;Ljava/lang/String;)V");
		if (failed(env) || !ctor || !put)
			return false;
		jobject values = env->NewObject(cvClass, ctor);
		if (failed(env) || !values)
			return false;
		const std::pair<const char*, std::string> fields[] = {
			{"_display_name", name}, {"mime_type", "application/zip"}, {"relative_path", RELATIVE_PATH}};
		for (const auto& kv : fields)
		{
			env->CallVoidMethod(values, put, env->NewStringUTF(kv.first), env->NewStringUTF(kv.second.c_str()));
			if (failed(env))
				return false;
		}

		jclass crClass = env->GetObjectClass(cr);
		jmethodID insert = env->GetMethodID(crClass, "insert",
		                                    "(Landroid/net/Uri;Landroid/content/ContentValues;)Landroid/net/Uri;");
		jmethodID openOut = env->GetMethodID(crClass, "openOutputStream", "(Landroid/net/Uri;)Ljava/io/OutputStream;");
		jmethodID remove = env->GetMethodID(crClass, "delete",
		                                    "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I");
		if (failed(env) || !insert || !openOut || !remove)
			return false;
		jobject uri = env->CallObjectMethod(cr, insert, coll, values);
		if (failed(env) || !uri)
			return false;

		bool ok = false;
		jobject out = env->CallObjectMethod(cr, openOut, uri);
		if (!failed(env) && out)
		{
			jclass outClass = env->GetObjectClass(out);
			jmethodID write = env->GetMethodID(outClass, "write", "([B)V");
			jmethodID close = env->GetMethodID(outClass, "close", "()V");
			jbyteArray array = env->NewByteArray((jsize)zip.size());
			if (!failed(env) && write && close && array)
			{
				env->SetByteArrayRegion(array, 0, (jsize)zip.size(), reinterpret_cast<const jbyte*>(zip.data()));
				env->CallVoidMethod(out, write, array);
				ok = !failed(env);
				env->CallVoidMethod(out, close);
				ok = !failed(env) && ok;
			}
		}
		if (!ok)
		{
			// no half written file left in Download
			env->CallIntMethod(cr, remove, uri, nullptr, nullptr);
			failed(env);
		}
		return ok;
	}

	void mediaList(std::vector<Stored>& out)
	{
		Frame fr;
		JNIEnv* env = fr.env;
		if (!fr.ok || !mediaStore(env))
			return;
		jobject cr = contentResolver(env);
		jobject coll = downloads(env);
		jclass stringClass = env->FindClass("java/lang/String");
		if (failed(env) || !cr || !coll || !stringClass)
			return;
		jobjectArray projection = env->NewObjectArray(2, stringClass, nullptr);
		if (failed(env) || !projection)
			return;
		env->SetObjectArrayElement(projection, 0, env->NewStringUTF("_id"));
		env->SetObjectArrayElement(projection, 1, env->NewStringUTF("_display_name"));
		jobjectArray args = env->NewObjectArray(1, stringClass, env->NewStringUTF((std::string(PREFIX) + "%").c_str()));
		jclass crClass = env->GetObjectClass(cr);
		jmethodID query = env->GetMethodID(crClass, "query",
			"(Landroid/net/Uri;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;)Landroid/database/Cursor;");
		if (failed(env) || !args || !query)
			return;
		jobject cursor = env->CallObjectMethod(cr, query, coll, projection, env->NewStringUTF("_display_name LIKE ?"),
		                                       args, env->NewStringUTF("_display_name DESC"));
		if (failed(env) || !cursor)
			return;
		jclass cursorClass = env->GetObjectClass(cursor);
		jmethodID next = env->GetMethodID(cursorClass, "moveToNext", "()Z");
		jmethodID getLong = env->GetMethodID(cursorClass, "getLong", "(I)J");
		jmethodID getString = env->GetMethodID(cursorClass, "getString", "(I)Ljava/lang/String;");
		jmethodID close = env->GetMethodID(cursorClass, "close", "()V");
		if (failed(env) || !next || !getLong || !getString || !close)
			return;
		while (env->CallBooleanMethod(cursor, next) && !failed(env))
		{
			const jlong id = env->CallLongMethod(cursor, getLong, 0);
			jstring jname = (jstring)env->CallObjectMethod(cursor, getString, 1);
			if (failed(env))
				break;
			if (!jname)
				continue;
			const char* chars = env->GetStringUTFChars(jname, nullptr);
			if (chars)
			{
				const std::string name = chars;
				env->ReleaseStringUTFChars(jname, chars);
				if (endsWith(name, ".zip"))
					out.push_back(Stored{name, "media:" + std::to_string((long long)id)});
			}
			env->DeleteLocalRef(jname);
		}
		failed(env);
		env->CallVoidMethod(cursor, close);
	}

	bool mediaLoad(long long id, std::vector<uint8_t>& zip)
	{
		Frame fr;
		JNIEnv* env = fr.env;
		if (!fr.ok || !mediaStore(env))
			return false;
		jobject cr = contentResolver(env);
		jobject coll = downloads(env);
		jclass uris = env->FindClass("android/content/ContentUris");
		if (failed(env) || !cr || !coll || !uris)
			return false;
		jmethodID withId = env->GetStaticMethodID(uris, "withAppendedId", "(Landroid/net/Uri;J)Landroid/net/Uri;");
		if (failed(env) || !withId)
			return false;
		jobject uri = env->CallStaticObjectMethod(uris, withId, coll, (jlong)id);
		jclass crClass = env->GetObjectClass(cr);
		jmethodID openIn = env->GetMethodID(crClass, "openInputStream", "(Landroid/net/Uri;)Ljava/io/InputStream;");
		if (failed(env) || !uri || !openIn)
			return false;
		jobject in = env->CallObjectMethod(cr, openIn, uri);
		if (failed(env) || !in)
			return false;
		jclass inClass = env->GetObjectClass(in);
		jmethodID read = env->GetMethodID(inClass, "read", "([B)I");
		jmethodID close = env->GetMethodID(inClass, "close", "()V");
		jbyteArray buf = env->NewByteArray(65536);
		if (failed(env) || !read || !close || !buf)
			return false;
		zip.clear();
		bool ok = true;
		for (;;)
		{
			const jint n = env->CallIntMethod(in, read, buf);
			if (failed(env))
			{
				ok = false;
				break;
			}
			if (n < 0)
				break;
			const std::size_t at = zip.size();
			zip.resize(at + n);
			env->GetByteArrayRegion(buf, 0, n, reinterpret_cast<jbyte*>(zip.data() + at));
			if (zip.size() > MAX_SIZE)
			{
				ok = false;
				break;
			}
		}
		env->CallVoidMethod(in, close);
		return !failed(env) && ok;
	}
#endif
}

std::string fileName()
{
	const std::time_t now = std::time(nullptr);
	std::tm tm{};
#if defined(_WIN32)
	localtime_s(&tm, &now);
#else
	localtime_r(&now, &tm);
#endif
	char buf[64];
	std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", &tm);
	return std::string(PREFIX) + buf + ".zip";
}

std::vector<uint8_t> create()
{
	std::vector<Zip::Entry> entries;
	entries.push_back(Zip::Entry{"manifest.json", bytes(
		std::string("{\"game\":\"blobby3\",\"format\":") + std::to_string(FORMAT) +
		",\"version\":\"" + BLOBBY3_VERSION + "\",\"platform\":\"" + platform() +
		"\",\"date\":" + std::to_string((long long)std::time(nullptr)) + "}\n")});

	for (const char* name : SETTINGS)
	{
		Zip::Entry e{name, {}};
		if (readWriteDir(name, e.data))
			entries.push_back(std::move(e));
	}

	if (char** files = PHYSFS_enumerateFiles("replays"))
	{
		for (char** f = files; *f; ++f)
		{
			Zip::Entry e{std::string("replays/") + *f, {}};
			if (safeName(*f, {".bvr", ".bvf"}) && readWriteDir(e.name, e.data))
				entries.push_back(std::move(e));
		}
		PHYSFS_freeList(files);
	}

	for (const MatchHistory::Entry& match : MatchHistory::list())
		for (const char* ext : {".jsonl", ".txt", ".bvf"})
		{
			std::string data;
			if (MatchHistory::read(match.base + ext, data))
				entries.push_back(Zip::Entry{"history/" + match.base + ext, bytes(data)});
		}

	return Zip::write(entries);
}

Result restore(const std::vector<uint8_t>& zip, int& files)
{
	files = 0;
	std::vector<Zip::Entry> entries;
	std::string error;
	if (!Zip::read(zip, entries, MAX_SIZE, error))
		return error == "not a zip" ? Result::NOT_A_BACKUP : Result::BROKEN;

	auto manifest = std::find_if(entries.begin(), entries.end(),
	                             [](const Zip::Entry& e) { return e.name == "manifest.json"; });
	if (manifest == entries.end())
		return Result::NOT_A_BACKUP;
	const std::string line(manifest->data.begin(), manifest->data.end());
	const int format = std::atoi(MatchHistory::jsonValue(line, "format").c_str());
	if (MatchHistory::jsonValue(line, "game") != "blobby3" || format < 1)
		return Result::NOT_A_BACKUP;
	if (format > FORMAT)
		return Result::NEWER_FORMAT;

	// everything is checked before the first file is written
	std::vector<const Zip::Entry*> settings, replays, history;
	for (const Zip::Entry& e : entries)
	{
		if (e.name == SETTINGS[0] || e.name == SETTINGS[1])
		{
			if (!validSettings(e.data))
				return Result::BROKEN;
			settings.push_back(&e);
		}
		else if (e.name.compare(0, 8, "replays/") == 0 && safeName(e.name.substr(8), {".bvr", ".bvf"}))
			replays.push_back(&e);
		else if (e.name.compare(0, 8, "history/") == 0 && safeName(e.name.substr(8), {".jsonl", ".txt", ".bvf"}))
			history.push_back(&e);
		// anything else (newer formats, junk) is left out
	}
	if (std::none_of(settings.begin(), settings.end(),
	                 [](const Zip::Entry* e) { return e->name == SETTINGS[0]; }))
		return Result::NOT_A_BACKUP;

	// the settings in use now stay in backup_before_import/
	PHYSFS_mkdir(KEPT_DIR);
	for (const char* name : SETTINGS)
	{
		std::vector<uint8_t> current;
		if (readWriteDir(name, current) && !writeWriteDir(std::string(KEPT_DIR) + "/" + name, current))
			return Result::WRITE_FAILED;
	}

	PHYSFS_mkdir("replays");
	for (const Zip::Entry* e : settings)
	{
		if (!writeWriteDir(e->name, e->data))
			return Result::WRITE_FAILED;
		++files;
	}
	for (const Zip::Entry* e : replays)
	{
		if (!writeWriteDir(e->name, e->data))
			return Result::WRITE_FAILED;
		++files;
	}
	for (const Zip::Entry* e : history)
	{
		if (!MatchHistory::write(e->name.substr(8), e->data))
			return Result::WRITE_FAILED;
		++files;
	}
	MatchHistory::prune();
	return Result::OK;
}

bool save(const std::string& name, const std::vector<uint8_t>& zip, std::string& where)
{
#if defined(__ANDROID__)
	if (mediaSave(name, zip))
	{
		where = std::string(RELATIVE_PATH) + name;
		return true;
	}
#endif
	const std::string dir = localDir();
	if (dir.empty() || !writeFile(dir + name, zip))
		return false;
	where = dir + name;
	return true;
}

std::vector<Stored> list()
{
	std::vector<Stored> out;
#if defined(__ANDROID__)
	mediaList(out);
#endif
	const std::string dir = localDir();
	if (!dir.empty())
		for (const std::string& n : PlatformFiles::list(dir))
			if (n.compare(0, std::char_traits<char>::length(PREFIX), PREFIX) == 0 && endsWith(n, ".zip"))
				out.push_back(Stored{n, "file:" + dir + n});
	// the names hold the date: newest first
	std::stable_sort(out.begin(), out.end(), [](const Stored& a, const Stored& b) { return a.name > b.name; });
	return out;
}

bool load(const Stored& stored, std::vector<uint8_t>& zip)
{
#if defined(__ANDROID__)
	if (stored.ref.compare(0, 6, "media:") == 0)
		return mediaLoad(std::atoll(stored.ref.c_str() + 6), zip);
#endif
	if (stored.ref.compare(0, 5, "file:") == 0)
		return readFile(stored.ref.substr(5), zip);
	return false;
}

bool canPick()
{
#if defined(__ANDROID__)
	static int found = -1;
	if (found < 0)
	{
		Frame fr;
		JNIEnv* env = fr.env;
		jobject activity = fr.ok ? (jobject)SDL_AndroidGetActivity() : nullptr;
		found = activity && env->GetMethodID(env->GetObjectClass(activity), "pickBackup", "()Z") && !failed(env);
	}
	return found == 1;
#else
	return false;
#endif
}

bool pick()
{
#if defined(__ANDROID__)
	if (!canPick())
		return false;
	{
		std::lock_guard<std::mutex> lock(gPickMutex);
		gPick = Pick::WAITING;
	}
	Frame fr;
	JNIEnv* env = fr.env;
	jobject activity = fr.ok ? (jobject)SDL_AndroidGetActivity() : nullptr;
	jmethodID m = activity ? env->GetMethodID(env->GetObjectClass(activity), "pickBackup", "()Z") : nullptr;
	const bool ok = m && !failed(env) && env->CallBooleanMethod(activity, m) && !failed(env);
	if (!ok)
	{
		std::lock_guard<std::mutex> lock(gPickMutex);
		gPick = Pick::NONE;
	}
	return ok;
#else
	return false;
#endif
}

Pick picked(std::vector<uint8_t>& zip, std::string& name)
{
	std::lock_guard<std::mutex> lock(gPickMutex);
	const Pick p = gPick;
	if (p == Pick::DONE)
	{
		zip.swap(gPickData);
		name.swap(gPickName);
		gPickData.clear();
	}
	if (p == Pick::DONE || p == Pick::CANCELLED)
		gPick = Pick::NONE;
	return p;
}

void requestExit()
{
	gExit = true;
}

bool exitRequested()
{
	return gExit;
}

}

#if defined(__ANDROID__)
extern "C" JNIEXPORT void JNICALL
Java_it_sixpain_blobby3_Blobby_nativeBackupPicked(JNIEnv* env, jobject, jbyteArray data, jstring name)
{
	std::vector<uint8_t> bytes;
	if (data)
	{
		bytes.resize((std::size_t)env->GetArrayLength(data));
		env->GetByteArrayRegion(data, 0, (jsize)bytes.size(), reinterpret_cast<jbyte*>(bytes.data()));
	}
	std::string text;
	if (name)
		if (const char* chars = env->GetStringUTFChars(name, nullptr))
		{
			text = chars;
			env->ReleaseStringUTFChars(name, chars);
		}
	std::lock_guard<std::mutex> lock(Backup::gPickMutex);
	Backup::gPick = data ? Backup::Pick::DONE : Backup::Pick::CANCELLED;
	Backup::gPickData.swap(bytes);
	Backup::gPickName = text;
}
#endif
