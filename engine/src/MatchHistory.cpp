/*=============================================================================
Blobby Volley 3 - the saved matches: logs and replays (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "MatchHistory.h"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cstdlib>

#include <SDL.h>
#include <physfs.h>
#if defined(__ANDROID__)
#include <jni.h>
#endif

#include "FileSystem.h"
#include "PlatformFiles.h"

namespace MatchHistory
{

std::string dir()
{
	static std::string d;
	if (!d.empty())
		return d;
	std::string base;
#if defined(__ANDROID__)
	// a shell binary (blobby-abilitytest) has no Java side: the write dir
	if (!SDL_AndroidGetJNIEnv())
	{
		if (const char* w = PHYSFS_getWriteDir())
			base = w;
	}
	else if (const char* ext = SDL_AndroidGetExternalStoragePath())
		base = ext;
	else if (const char* in = SDL_AndroidGetInternalStoragePath())
		base = in;
#else
	// the write dir: the prefs folder in the game, the test folder in
	// blobby-abilitytest
	if (const char* w = PHYSFS_getWriteDir())
		base = w;
	else
		base = FileSystem::getSingleton().getPrefDir();
#endif
	if (!base.empty() && base.back() != '/' && base.back() != '\\')
		base += '/';
	d = base + "history/";
	PlatformFiles::makeDir(d);
	return d;
}

bool write(const std::string& name, const std::string& data)
{
	FILE* f = PlatformFiles::open(dir() + name, "wb");
	if (!f)
		return false;
	const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
	return std::fclose(f) == 0 && ok;
}

bool write(const std::string& name, const std::vector<uint8_t>& data)
{
	return write(name, std::string(data.begin(), data.end()));
}

bool read(const std::string& name, std::string& data)
{
	FILE* f = PlatformFiles::open(dir() + name, "rb");
	if (!f)
		return false;
	data.clear();
	char buf[65536];
	std::size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
		data.append(buf, n);
	std::fclose(f);
	return true;
}

bool exists(const std::string& name)
{
	return PlatformFiles::exists(dir() + name);
}

void remove(const std::string& base)
{
	for (const char* ext : {".jsonl", ".txt", ".bvf"})
		PlatformFiles::remove(dir() + base + ext);
}

std::string jsonValue(const std::string& line, const std::string& key)
{
	const std::string k = "\"" + key + "\":";
	const std::size_t p = line.find(k);
	if (p == std::string::npos)
		return "";
	std::size_t a = p + k.size();
	if (a < line.size() && line[a] == '"')
	{
		std::string out;
		for (std::size_t i = a + 1; i < line.size() && line[i] != '"'; ++i)
		{
			if (line[i] == '\\' && i + 1 < line.size())
				++i;
			out += line[i];
		}
		return out;
	}
	std::size_t b = a;
	int depth = 0;
	while (b < line.size() && (depth > 0 || (line[b] != ',' && line[b] != '}')))
	{
		if (line[b] == '[')
			++depth;
		else if (line[b] == ']')
			--depth;
		++b;
	}
	return line.substr(a, b - a);
}

namespace
{
	std::vector<std::string> bases()
	{
		std::vector<std::string> out;
		for (const std::string& n : PlatformFiles::list(dir()))
		{
			const std::string ext = ".jsonl";
			if (n.size() > ext.size() && n.compare(n.size() - ext.size(), ext.size(), ext) == 0)
				out.push_back(n.substr(0, n.size() - ext.size()));
		}
		// the names hold the date: newest first
		std::sort(out.rbegin(), out.rend());
		return out;
	}
}

std::vector<Entry> list()
{
	std::vector<Entry> out;
	for (const std::string& b : bases())
	{
		Entry e;
		e.base = b;
		std::string text;
		if (!read(b + ".jsonl", text))
			continue;
		const std::string first = text.substr(0, text.find('\n'));
		std::size_t end = text.find_last_not_of('\n');
		std::string last = end == std::string::npos ? "" : text.substr(0, end + 1);
		last = last.substr(last.rfind('\n') == std::string::npos ? 0 : last.rfind('\n') + 1);
		e.mode = jsonValue(first, "mode");
		e.date = std::atoll(jsonValue(first, "date").c_str());
		e.completed = jsonValue(last, "completed") == "true";
		e.title = jsonValue(last, "title");
		if (e.title.empty())
			e.title = b;
		e.replay = exists(b + ".bvf");
		// "set_scores":[[15,12],[9,15]] (none before the sets were saved)
		const std::string sets = jsonValue(last, "set_scores");
		std::vector<int> nums;
		for (std::size_t i = 0; i < sets.size(); ++i)
			if (std::isdigit((unsigned char)sets[i]))
			{
				nums.push_back(std::atoi(sets.c_str() + i));
				while (i + 1 < sets.size() && std::isdigit((unsigned char)sets[i + 1]))
					++i;
			}
		for (std::size_t i = 0; i + 1 < nums.size(); i += 2)
			e.sets.emplace_back(nums[i], nums[i + 1]);
		out.push_back(e);
	}
	return out;
}

void prune()
{
	const std::vector<std::string> all = bases();
	for (std::size_t i = 0; i < all.size(); ++i)
	{
		if ((int)i >= KEEP_LOGS)
			remove(all[i]);
		else if ((int)i >= KEEP_REPLAYS)
			PlatformFiles::remove(dir() + all[i] + ".bvf");
	}
}

bool share(const std::string& subject, const std::string& text)
{
#if defined(__ANDROID__)
	// Intent(ACTION_SEND) with the text, through the system's chooser
	JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
	jobject activity = (jobject)SDL_AndroidGetActivity();
	if (env && activity)
	{
		bool ok = false;
		jclass intentClass = env->FindClass("android/content/Intent");
		if (intentClass)
		{
			jmethodID ctor = env->GetMethodID(intentClass, "<init>", "(Ljava/lang/String;)V");
			jmethodID putExtra = env->GetMethodID(intentClass, "putExtra", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
			jmethodID setType = env->GetMethodID(intentClass, "setType", "(Ljava/lang/String;)Landroid/content/Intent;");
			jmethodID chooser = env->GetStaticMethodID(intentClass, "createChooser",
			                                           "(Landroid/content/Intent;Ljava/lang/CharSequence;)Landroid/content/Intent;");
			jclass actClass = env->GetObjectClass(activity);
			jmethodID start = env->GetMethodID(actClass, "startActivity", "(Landroid/content/Intent;)V");
			if (ctor && putExtra && setType && chooser && start)
			{
				jstring action = env->NewStringUTF("android.intent.action.SEND");
				jobject intent = env->NewObject(intentClass, ctor, action);
				jstring mime = env->NewStringUTF("text/plain");
				jobject r1 = env->CallObjectMethod(intent, setType, mime);
				jstring kText = env->NewStringUTF("android.intent.extra.TEXT");
				jstring kSubject = env->NewStringUTF("android.intent.extra.SUBJECT");
				jstring vText = env->NewStringUTF(text.c_str());
				jstring vSubject = env->NewStringUTF(subject.c_str());
				jobject r2 = env->CallObjectMethod(intent, putExtra, kText, vText);
				jobject r3 = env->CallObjectMethod(intent, putExtra, kSubject, vSubject);
				jobject pick = env->CallStaticObjectMethod(intentClass, chooser, intent, vSubject);
				if (pick && !env->ExceptionCheck())
				{
					env->CallVoidMethod(activity, start, pick);
					ok = !env->ExceptionCheck();
				}
				for (jobject o : {(jobject)action, intent, (jobject)mime, r1, (jobject)kText, (jobject)kSubject,
				                  (jobject)vText, (jobject)vSubject, r2, r3, pick})
					if (o)
						env->DeleteLocalRef(o);
			}
			if (actClass)
				env->DeleteLocalRef(actClass);
			env->DeleteLocalRef(intentClass);
		}
		if (env->ExceptionCheck())
		{
			env->ExceptionClear();
			ok = false;
		}
		env->DeleteLocalRef(activity);
		if (ok)
			return true;
	}
#endif
	(void)subject;
	return SDL_SetClipboardText(text.c_str()) == 0;
}

}
