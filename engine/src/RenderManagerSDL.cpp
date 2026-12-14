/*=============================================================================
Blobby Volley 2
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

/* header include */
#include "RenderManagerSDL.h"
#include "DarkAura.h"
#include "DivineAura.h"
#include "SuperAura.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "View.h"

#ifdef __ANDROID__
#include <dlfcn.h>
#include <android/native_window.h>
#include <SDL_syswm.h>
#endif
#include "BlobParts.h"

/* includes */
#include "FileExceptions.h"
#include "DuelMatchState.h"

/* implementation */
SDL_Surface* RenderManagerSDL::colorSurface(SDL_Surface *surface, Color color)
{
	// Create new surface
	SDL_Surface *newSurface = SDL_ConvertSurfaceFormat(surface, SDL_PIXELFORMAT_ABGR8888, 0);

	SDL_LockSurface(newSurface);

	Uint32* surface_pixels = (Uint32*)newSurface->pixels;

	for (int p = 0; p < newSurface->w * newSurface->h; ++p)
	{
		SDL_Color pixel;
		SDL_GetRGBA(surface_pixels[p], newSurface->format, &pixel.r, &pixel.g, &pixel.b, &pixel.a);

		const bool color_key = !(pixel.r | pixel.g | pixel.b);

		if(!color_key)
		{
			int rr = (int(pixel.r) * int(color.r)) >> 8;
			int rg = (int(pixel.g) * int(color.g)) >> 8;
			int rb = (int(pixel.b) * int(color.b)) >> 8;
			int fak = int(pixel.r) * 5 - 4 * 256 - 138;

			auto clamp = [fak](int value) {
				// Bright pixels in the original image should remain bright!
				if (fak > 0)
					value += fak;
				// This is clamped to 1 because dark colors may would be
				// color-keyed otherwise
				return std::max(1, std::min(value, 255));
			};

			surface_pixels[p] = SDL_MapRGBA(newSurface->format, clamp(rr), clamp(rg), clamp(rb), pixel.a);
		}


	}
	SDL_UnlockSurface(newSurface);

	// Use a black color-key
	SDL_SetColorKey(newSurface, SDL_TRUE, SDL_MapRGB(newSurface->format, 0, 0, 0));

	return newSurface;
}

RenderManagerSDL::RenderManagerSDL() = default;

std::unique_ptr<RenderManager> RenderManager::createRenderManagerSDL()
{
	return std::unique_ptr<RenderManager>{new RenderManagerSDL()};
}

void RenderManagerSDL::init(int xResolution, int yResolution, bool fullscreen)
{
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

	// Set modesetting
	Uint32 screenFlags = 0;
#ifdef __SWITCH__
	screenFlags |= SDL_WINDOW_FULLSCREEN;
#else
	if (fullscreen)
	{
#if (defined __ANDROID__)
		screenFlags |= SDL_WINDOW_FULLSCREEN;
#else
		// desktop: the screen as it is (no mode change to 800x600)
		screenFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
	}
	else
	{
		screenFlags |= SDL_WINDOW_RESIZABLE;
	}
#endif
	// Create window
	mWindow = SDL_CreateWindow(AppTitle,
		SDL_WINDOWPOS_UNDEFINED,
		SDL_WINDOWPOS_UNDEFINED,
		xResolution, yResolution,
		screenFlags);

#if !(defined __SWITCH__) && !(defined BUILD_MACOS_BUNDLE) && !(defined __ANDROID__)
	// Set icon
	SDL_Surface* icon = loadSurface("Icon.bmp");
	SDL_SetColorKey(icon, SDL_TRUE,
			SDL_MapRGB(icon->format, 0, 0, 0));
	SDL_SetWindowIcon(mWindow, icon);
	SDL_FreeSurface(icon);
#endif

	// Create renderer to draw in window
#ifdef __SWITCH__
	mRenderer = SDL_CreateRenderer(mWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
#else
	mRenderer = SDL_CreateRenderer(mWindow, -1, 0);
#endif

	// Hide mousecursor
	SDL_ShowCursor(0);

	// Create rendertarget to make window resizeable. On wide screens the
	// target is wider than 800 (see View.h); the 800x600 frame is centred.
	{
		int windowW = 0, windowH = 0;
		SDL_GetWindowSize(mWindow, &windowW, &windowH);
		View::setWindowSize(windowW, windowH);
	}
	createRenderTarget();

	loadResources();
}

void RenderManagerSDL::createRenderTarget()
{
	if (mRenderTarget)
		SDL_DestroyTexture(mRenderTarget);
	mTargetWidth = View::width();
	mRenderTarget = SDL_CreateTexture(mRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
	                                  mTargetWidth, View::FRAME_H);
	SDL_SetRenderTarget(mRenderer, mRenderTarget);
	SDL_SetRenderDrawColor(mRenderer, 0, 0, 0, 255);
	SDL_RenderClear(mRenderer);
	// bound again by beginFrame()
	SDL_SetRenderTarget(mRenderer, nullptr);
}

/* The render target is bound only while a frame is drawn. On Android a
   window resize (e.g. the system bars hiding on resume) is sent from the Java
   UI thread, and SDL's renderer event watch then switches the render target
   from that thread, making the GL context current there: the game thread can
   no longer use it (EGL_BAD_ACCESS every frame, black screen). With no target
   bound outside the frame, SDL leaves the context alone. The game thread
   pauses inside SDL_PollEvent, i.e. outside the frame. */
void RenderManagerSDL::beginFrame()
{
	mCameraDone = false;
	mBloodDrawnThisFrame = false;
	SDL_SetRenderTarget(mRenderer, mRenderTarget);
	setFrameViewport();
}

void RenderManagerSDL::endFrame()
{
	SDL_SetRenderTarget(mRenderer, nullptr);
}

void RenderManagerSDL::setFrameViewport()
{
	const SDL_Rect frame = {View::offsetX(), 0, View::FRAME_W, View::FRAME_H};
	SDL_RenderSetViewport(mRenderer, &frame);
}

void RenderManagerSDL::setFullViewport()
{
	const SDL_Rect full = {0, 0, View::width(), View::FRAME_H};
	SDL_RenderSetViewport(mRenderer, &full);
}

SDL_Rect RenderManagerSDL::backgroundSource() const
{
	// centre crop of the background with the canvas aspect ratio;
	// a background narrower than that (e.g. an old 800x600 one) is stretched
	int tw = 0, th = 0;
	SDL_QueryTexture(mBackground, nullptr, nullptr, &tw, &th);
	int srcW = std::min(tw, (int)std::lround(double(th) * View::width() / View::FRAME_H));
	return SDL_Rect{(tw - srcW) / 2, 0, srcW, th};
}

void RenderManagerSDL::drawBackground()
{
	setFullViewport();
	const SDL_Rect src = backgroundSource();
	SDL_RenderCopy(mRenderer, mBackground, &src, nullptr);

	const int ox = View::offsetX();
	if (ox > 0)
	{
		// side bands: the scenery continues, dimmed, outside the walls
		SDL_SetTextureColorMod(mOverlayTexture, 8, 8, 20);
		SDL_SetTextureAlphaMod(mOverlayTexture, 190);
		const SDL_Rect left = {0, 0, ox, View::FRAME_H};
		const SDL_Rect right = {ox + View::FRAME_W, 0, View::width() - ox - View::FRAME_W, View::FRAME_H};
		SDL_RenderCopy(mRenderer, mOverlayTexture, nullptr, &left);
		SDL_RenderCopy(mRenderer, mOverlayTexture, nullptr, &right);
		// the walls the ball bounces off
		SDL_SetTextureColorMod(mOverlayTexture, 255, 255, 255);
		SDL_SetTextureAlphaMod(mOverlayTexture, 140);
		const SDL_Rect wallL = {ox - 4, 0, 4, View::FRAME_H};
		const SDL_Rect wallR = {ox + View::FRAME_W, 0, 4, View::FRAME_H};
		SDL_RenderCopy(mRenderer, mOverlayTexture, nullptr, &wallL);
		SDL_RenderCopy(mRenderer, mOverlayTexture, nullptr, &wallR);
	}
	setFrameViewport();
}

void RenderManagerSDL::setBlobParts(int player, const std::vector<std::string>& parts)
{
	if (player >= 0 && player < MAX_PLAYERS)
		mBlobParts[player] = parts;
}

void RenderManagerSDL::drawGlow(const Vector2& pos, float radius, const Color& col, float intensity)
{
	BufferedImage* img = getImage("gfx/fx_glow.bmp");
	if (!img || intensity <= 0.f)
		return;
	SDL_SetTextureBlendMode(img->sdlImage, SDL_BLENDMODE_ADD);
	SDL_SetTextureColorMod(img->sdlImage, col.r, col.g, col.b);
	SDL_SetTextureAlphaMod(img->sdlImage, (Uint8)std::lround(std::min(1.f, intensity) * 255));
	const SDL_Rect r = {(int)std::lround(pos.x - radius), (int)std::lround(pos.y - radius),
	                    (int)std::lround(2 * radius), (int)std::lround(2 * radius)};
	SDL_RenderCopy(mRenderer, img->sdlImage, nullptr, &r);
}

void RenderManagerSDL::drawSprite(const std::string& file, const Vector2& pos, float size, float angle,
                                  const Color& col, float alpha)
{
	BufferedImage* img = getImage(file);
	if (!img || alpha <= 0.f || size < 1.f)
		return;
	SDL_SetTextureBlendMode(img->sdlImage, SDL_BLENDMODE_BLEND);
	SDL_SetTextureColorMod(img->sdlImage, col.r, col.g, col.b);
	SDL_SetTextureAlphaMod(img->sdlImage, (Uint8)std::lround(std::min(1.f, alpha) * 255));
	const float h = img->w > 0 ? size * img->h / img->w : size;
	const SDL_FRect r = {pos.x - size / 2, pos.y - h / 2, size, h};
	SDL_RenderCopyExF(mRenderer, img->sdlImage, nullptr, &r, angle, nullptr, SDL_FLIP_NONE);
	SDL_SetTextureColorMod(img->sdlImage, 255, 255, 255);
	SDL_SetTextureAlphaMod(img->sdlImage, 255);
}

void RenderManagerSDL::drawSpriteAdd(const std::string& file, const Vector2& pos, float size, float angle,
                                     const Color& col, float alpha)
{
	BufferedImage* img = getImage(file);
	if (!img || alpha <= 0.f || size < 1.f)
		return;
	SDL_SetTextureBlendMode(img->sdlImage, SDL_BLENDMODE_ADD);
	SDL_SetTextureColorMod(img->sdlImage, col.r, col.g, col.b);
	SDL_SetTextureAlphaMod(img->sdlImage, (Uint8)std::lround(std::min(1.f, alpha) * 255));
	const float h = img->w > 0 ? size * img->h / img->w : size;
	const SDL_FRect r = {pos.x - size / 2, pos.y - h / 2, size, h};
	SDL_RenderCopyExF(mRenderer, img->sdlImage, nullptr, &r, angle, nullptr, SDL_FLIP_NONE);
	SDL_SetTextureColorMod(img->sdlImage, 255, 255, 255);
	SDL_SetTextureAlphaMod(img->sdlImage, 255);
	SDL_SetTextureBlendMode(img->sdlImage, SDL_BLENDMODE_BLEND);
}

void RenderManagerSDL::drawSpriteTint(const std::string& file, const Vector2& pos, float size, float angle,
                                      const Color& col, float alpha)
{
	if (alpha <= 0.f || size < 1.f)
		return;
	// a white copy of the sprite with its brightness as the alpha channel,
	// kept with the other images (freed with them)
	const std::string key = "~tint~" + file;
	BufferedImage* img = nullptr;
	auto found = mImageMap.find(key);
	if (found != mImageMap.end())
		img = found->second;
	else if (mMissingImages.count(key))
		return;
	else
	{
		try
		{
			SDL_Surface* src = loadSurface(file);
			SDL_Surface* rgba = SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ABGR8888, 0);
			SDL_FreeSurface(src);
			if (!rgba)
				throw FileLoadException(file);
			SDL_LockSurface(rgba);
			for (int y = 0; y < rgba->h; ++y)
			{
				Uint32* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(rgba->pixels) + y * rgba->pitch);
				for (int x = 0; x < rgba->w; ++x)
				{
					Uint8 r, g, b, a;
					SDL_GetRGBA(row[x], rgba->format, &r, &g, &b, &a);
					row[x] = SDL_MapRGBA(rgba->format, 255, 255, 255, std::max(r, std::max(g, b)));
				}
			}
			SDL_UnlockSurface(rgba);
			img = new BufferedImage;
			img->sdlImage = SDL_CreateTextureFromSurface(mRenderer, rgba);
			img->w = rgba->w;
			img->h = rgba->h;
			SDL_FreeSurface(rgba);
			SDL_SetTextureBlendMode(img->sdlImage, SDL_BLENDMODE_BLEND);
			mImageMap[key] = img;
		}
		catch (const FileLoadException&)
		{
			mMissingImages.insert(key);
			return;
		}
	}
	SDL_SetTextureColorMod(img->sdlImage, col.r, col.g, col.b);
	SDL_SetTextureAlphaMod(img->sdlImage, (Uint8)std::lround(std::min(1.f, alpha) * 255));
	const float h = img->w > 0 ? size * img->h / img->w : size;
	const SDL_FRect r = {pos.x - size / 2, pos.y - h / 2, size, h};
	SDL_RenderCopyExF(mRenderer, img->sdlImage, nullptr, &r, angle, nullptr, SDL_FLIP_NONE);
}

void RenderManagerSDL::drawBlobGhost(int player, const Vector2& pos, float alpha)
{
	auto& blobs = player == LEFT_PLAYER ? mLeftBlob : mRightBlob;
	if (blobs.empty())
		return;
	SDL_Texture* tex = blobs[0].mSDLsf;
	SDL_SetTextureAlphaMod(tex, (Uint8)std::lround(std::max(0.f, std::min(1.f, alpha)) * 255));
	SDL_Rect r = blobRect(pos);
	SDL_RenderCopy(mRenderer, tex, nullptr, &r);
	SDL_SetTextureAlphaMod(tex, 255);
}

BufferedImage* RenderManagerSDL::getImage(const std::string& filename)
{
	auto found = mImageMap.find(filename);
	if (found != mImageMap.end())
		return found->second;
	if (mMissingImages.count(filename))
		return nullptr;
	try
	{
		SDL_Surface* tmpSurface = loadSurface(filename);
		SDL_SetColorKey(tmpSurface, SDL_TRUE, SDL_MapRGB(tmpSurface->format, 0, 0, 0));
		BufferedImage* image = new BufferedImage;
		image->sdlImage = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
		image->w = tmpSurface->w;
		image->h = tmpSurface->h;
		SDL_FreeSurface(tmpSurface);
		mImageMap[filename] = image;
		return image;
	}
	catch (const FileLoadException&)
	{
		mMissingImages.insert(filename);
		return nullptr;
	}
}

void RenderManagerSDL::drawBlobParts(int player, int frame, const SDL_Rect& blob)
{
	// part sprites are the blob frame padded by PAD_X left/right and PAD_Y on top
	const float sx = blob.w / 75.f, sy = blob.h / 89.f;
	for (const auto& prefix : mBlobParts[player])
	{
		// the dark aura gives the blob its eyes of black fire instead (DarkAura::front);
		// a freed eye (setBlobAuraEyes) is its own again: that half of the sprite
		const bool eyesPart = prefix.find("eyes_") != std::string::npos;
		const int fire = eyesPart && mAuraStrength[player] > 0.5f ? mAuraEyes[player] & DarkAura::EYES_BOTH : 0;
		if (fire == DarkAura::EYES_BOTH)
			continue;
		BufferedImage* img = getImage(prefix + std::to_string(frame + 1) + ".bmp");
		if (!img)
			continue;
		SDL_Rect dst;
		dst.x = blob.x - (int)std::lround(BlobParts::PAD_X * sx);
		dst.y = blob.y - (int)std::lround(BlobParts::PAD_Y * sy);
		dst.w = (int)std::lround(img->w * sx);
		dst.h = (int)std::lround(img->h * sy);
		SDL_Rect src = {0, 0, img->w, img->h};
		if (fire)
		{
			// only the free half: the left one if the right eye burns, and back
			src.w = img->w / 2;
			const int dw = dst.w / 2;
			if (fire == DarkAura::EYE_LEFT)
			{
				src.x = img->w - src.w;
				dst.x += dst.w - dw;
			}
			dst.w = dw;
		}
		const float alpha = std::max(0.f, std::min(1.f, mBlobAlpha[player]));
		SDL_SetTextureAlphaMod(img->sdlImage, (Uint8)std::lround(alpha * 255));
		SDL_RenderCopy(mRenderer, img->sdlImage, &src, &dst);
		SDL_SetTextureAlphaMod(img->sdlImage, 255);
	}
}

void RenderManagerSDL::reloadGraphics()
{
	freeResources();
	loadResources();

	// the fresh blob textures are white: colorizeBlobs() recolours them on the
	// next draw because their cached colour differs. Blood is coloured eagerly
	// in setBlobColor(), so force it.
	for (int player = 0; player < MAX_PLAYERS; ++player)
	{
		Color current = mBlobColor[player];
		mBlobColor[player] = Color(255, 255, 255);
		setBlobColor(player, current);
	}
}

void RenderManagerSDL::loadResources()
{
	// Load all textures and surfaces to render the game
	SDL_Surface* tmpSurface;

	// Create a 1x1 black surface which will be scaled to draw an overlay
	tmpSurface = SDL_CreateRGBSurface(0, 1, 1, 32,
			0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
	// Because of SDL bug we can't check at the moment if color mod is available... no risk no fun ;)
	SDL_FillRect(tmpSurface, nullptr, SDL_MapRGB(tmpSurface->format, 255, 255, 255));
	mOverlayTexture = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FreeSurface(tmpSurface);

	// Create marker texture for mouse and ball
	tmpSurface = SDL_CreateRGBSurface(0, 5, 5, 32,
			0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
	SDL_FillRect(tmpSurface, nullptr, SDL_MapRGB(tmpSurface->format, 255, 255, 255));
	mMarker[0] = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FillRect(tmpSurface, nullptr, SDL_MapRGB(tmpSurface->format, 0, 0, 0));
	mMarker[1] = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FreeSurface(tmpSurface);

	// the ball above the screen: a small arrow pointing up, yellow with a dark
	// rim, so it stands out on light skies and on dark ones alike
	{
		const int W = 24, H = 18;
		tmpSurface = SDL_CreateRGBSurface(0, W, H, 32,
				0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
		SDL_FillRect(tmpSurface, nullptr, SDL_MapRGBA(tmpSurface->format, 0, 0, 0, 0));
		SDL_LockSurface(tmpSurface);
		for (int y = 0; y < H; ++y)
		{
			Uint32* row = (Uint32*)((Uint8*)tmpSurface->pixels + y * tmpSurface->pitch);
			for (int x = 0; x < W; ++x)
			{
				const float dx = std::fabs(x + 0.5f - W / 2.f);
				const float half = (y + 1) * (W / 2.f) / H;   // the outer edge at this row
				if (dx > half)
					continue;
				const bool fill = y >= 4 && y < H - 2 && dx <= half - 2.6f;
				Uint32 c;
				if (!fill)
					c = SDL_MapRGBA(tmpSurface->format, 24, 18, 6, 235);           // rim
				else if (x < W / 2 && dx > half - 4.1f)
					c = SDL_MapRGBA(tmpSurface->format, 255, 246, 170, 255);       // lit edge
				else
					c = SDL_MapRGBA(tmpSurface->format, 255, 212, 30, 255);        // yellow
				row[x] = c;
			}
		}
		SDL_UnlockSurface(tmpSurface);
		mBallArrow = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
		SDL_SetTextureBlendMode(mBallArrow, SDL_BLENDMODE_BLEND);
		SDL_FreeSurface(tmpSurface);
	}

	// Load background (the selected one if it still exists, else the default)
	try
	{
		tmpSurface = loadSurface(mBackgroundName);
	}
	catch (const FileLoadException&)
	{
		mBackgroundName = "backgrounds/strand2.bmp";
		tmpSurface = loadSurface(mBackgroundName);
	}
	mBackground = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	BufferedImage* bgImage = new BufferedImage;
	bgImage->w = tmpSurface->w;
	bgImage->h = tmpSurface->h;
	bgImage->sdlImage = mBackground;
	SDL_FreeSurface(tmpSurface);
	mImageMap["background"] = bgImage;

	// Load ball
	for (int i = 1; i <= 16; ++i)
	{
		// selected ball set, falling back to the default one
		try
		{
			tmpSurface = loadSurface(ballFile(i));
		}
		catch (const FileLoadException&)
		{
			setBallSet(DEFAULT_BALL);
			tmpSurface = loadSurface(ballFile(i));
		}
		SDL_SetColorKey(tmpSurface, SDL_TRUE,
				SDL_MapRGB(tmpSurface->format, 0, 0, 0));

		SDL_Texture *ballTexture = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
		SDL_FreeSurface(tmpSurface);
		mBall.push_back(ballTexture);
	}

	// Load ball shadow
	tmpSurface = loadSurface("gfx/schball.bmp");
	SDL_SetColorKey(tmpSurface, SDL_TRUE,
			SDL_MapRGB(tmpSurface->format, 0, 0, 0));

	SDL_SetSurfaceAlphaMod(tmpSurface, 127);
	mBallShadow = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
	SDL_FreeSurface(tmpSurface);

	// Load blobby and shadows surface
	// Load streamed textures for coloring
	for (int i = 1; i <= 5; ++i)
	{
		// Load blobby surface
		char filename[64];
		sprintf(filename, "gfx/blobbym%d.bmp", i);
		SDL_Surface* blobImage = loadSurface(filename);
		SDL_Surface* formattedBlobImage = SDL_ConvertSurfaceFormat(blobImage, SDL_PIXELFORMAT_ABGR8888, 0);
		SDL_FreeSurface(blobImage);

		SDL_SetColorKey(formattedBlobImage, SDL_TRUE,
				SDL_MapRGB(formattedBlobImage->format, 0, 0, 0));
		for(int j = 0; j < formattedBlobImage->w * formattedBlobImage->h; j++)
		{
			SDL_Color* pixel = &(((SDL_Color*)formattedBlobImage->pixels)[j]);
			if (!(pixel->r | pixel->g | pixel->b))
			{
				pixel->a = 0;
			}
		}

		mStandardBlob.push_back(formattedBlobImage);

		// Load blobby shadow surface
		sprintf(filename, "gfx/sch1%d.bmp", i);
		SDL_Surface* blobShadow = loadSurface(filename);
		SDL_Surface* formatedBlobShadowImage = SDL_ConvertSurfaceFormat(blobShadow, SDL_PIXELFORMAT_ABGR8888, 0);
		SDL_FreeSurface(blobShadow);

		SDL_SetSurfaceAlphaMod(formatedBlobShadowImage, 127);
		SDL_SetColorKey(formatedBlobShadowImage, SDL_TRUE, SDL_MapRGB(formatedBlobShadowImage->format, 0, 0, 0));
		for(int j = 0; j < formatedBlobShadowImage->w * formatedBlobShadowImage->h; j++)
		{
			SDL_Color* pixel = &(((SDL_Color*)formatedBlobShadowImage->pixels)[j]);
			if (!(pixel->r | pixel->g | pixel->b))
			{
				pixel->a = 0;
			} else {
				pixel->a = 127;
			}
		}

		mStandardBlobShadow.push_back(formatedBlobShadowImage);

		// Prepare blobby textures
		SDL_Texture* leftBlobTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formattedBlobImage->w, formattedBlobImage->h);
		SDL_SetTextureBlendMode(leftBlobTex, SDL_BLENDMODE_BLEND);
		SDL_UpdateTexture(leftBlobTex, nullptr, formattedBlobImage->pixels, formattedBlobImage->pitch);

		mLeftBlob.emplace_back(
				leftBlobTex,
				Color(255, 255, 255));

		SDL_Texture* rightBlobTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formattedBlobImage->w, formattedBlobImage->h);
		SDL_SetTextureBlendMode(rightBlobTex, SDL_BLENDMODE_BLEND);
		SDL_UpdateTexture(rightBlobTex, nullptr, formattedBlobImage->pixels, formattedBlobImage->pitch);

		mRightBlob.emplace_back(
				rightBlobTex,
				Color(255, 255, 255));

		// Prepare blobby shadow textures
		SDL_Texture* leftBlobShadowTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formatedBlobShadowImage->w, formatedBlobShadowImage->h);
		SDL_SetTextureBlendMode(leftBlobShadowTex, SDL_BLENDMODE_BLEND);
		mLeftBlobShadow.emplace_back(
				leftBlobShadowTex,
				Color(255, 255, 255));
		SDL_UpdateTexture(leftBlobShadowTex, nullptr, formatedBlobShadowImage->pixels, formatedBlobShadowImage->pitch);

		SDL_Texture* rightBlobShadowTex = SDL_CreateTexture(mRenderer,
				SDL_PIXELFORMAT_ABGR8888,
				SDL_TEXTUREACCESS_STREAMING,
				formatedBlobShadowImage->w, formatedBlobShadowImage->h);
		SDL_SetTextureBlendMode(rightBlobShadowTex, SDL_BLENDMODE_BLEND);
		mRightBlobShadow.emplace_back(
				rightBlobShadowTex,
				Color(255, 255, 255));
		SDL_UpdateTexture(rightBlobShadowTex, nullptr, formatedBlobShadowImage->pixels, formatedBlobShadowImage->pitch);
	}

	// Load font
	for (int i = 0; i <= 58; ++i)
	{
		char filename[64];
		sprintf(filename, "gfx/font%02d.bmp", i);
		SDL_Surface* tempFont = loadSurface(filename);

		// measure the glyph: first/last column with a non-black pixel
		{
			SDL_Surface* rgb = SDL_ConvertSurfaceFormat(tempFont, SDL_PIXELFORMAT_ARGB8888, 0);
			int left = rgb->w, right = -1;
			SDL_LockSurface(rgb);
			for (int y = 0; y < rgb->h; ++y)
			{
				const Uint32* row = (const Uint32*)((const Uint8*)rgb->pixels + y * rgb->pitch);
				for (int x = 0; x < rgb->w; ++x)
				{
					if (row[x] & 0x00FFFFFF)
					{
						left = std::min(left, x);
						right = std::max(right, x);
					}
				}
			}
			SDL_UnlockSurface(rgb);
			if (right < left)  // empty glyph (space)
				setGlyphMetric(i, 0, rgb->w * 5 / 12);
			else
				setGlyphMetric(i, left, right - left + 1);
			SDL_FreeSurface(rgb);
		}

		SDL_SetColorKey(tempFont, SDL_TRUE, SDL_MapRGB(tempFont->format, 0, 0, 0));
		mFont.push_back(SDL_CreateTextureFromSurface(mRenderer, tempFont));
		SDL_Surface* tempFont2 = highlightSurface(tempFont, 60);
		mHighlightFont.push_back(SDL_CreateTextureFromSurface(mRenderer, tempFont2));
		SDL_FreeSurface(tempFont);
		SDL_FreeSurface(tempFont2);
	}

	// Load blood surface
	SDL_Surface* blobStandardBlood = loadSurface("gfx/blood.bmp");
	SDL_Surface* formatedBlobStandardBlood = SDL_ConvertSurfaceFormat(blobStandardBlood, SDL_PIXELFORMAT_ABGR8888, 0);
	SDL_FreeSurface(blobStandardBlood);

	SDL_SetColorKey(formatedBlobStandardBlood, SDL_TRUE, SDL_MapRGB(formatedBlobStandardBlood->format, 0, 0, 0));
	for(int j = 0; j < formatedBlobStandardBlood->w * formatedBlobStandardBlood->h; j++)
	{
		SDL_Color* pixel = &(((SDL_Color*)formatedBlobStandardBlood->pixels)[j]);
		if (!(pixel->r | pixel->g | pixel->b))
		{
			pixel->a = 0;
		} else {
			pixel->a = 255;
		}
	}

	mStandardBlobBlood = formatedBlobStandardBlood;

	// Create streamed textures for blood
	SDL_Texture* leftBlobBlood = SDL_CreateTexture(mRenderer,
			SDL_PIXELFORMAT_ABGR8888,
			SDL_TEXTUREACCESS_STREAMING,
			formatedBlobStandardBlood->w, formatedBlobStandardBlood->h);
	SDL_SetTextureBlendMode(leftBlobBlood, SDL_BLENDMODE_BLEND);
	mLeftBlobBlood = DynamicColoredTexture(
			leftBlobBlood,
			Color(255, 0, 0));
	SDL_UpdateTexture(leftBlobBlood, nullptr, formatedBlobStandardBlood->pixels, formatedBlobStandardBlood->pitch);

	SDL_Texture* rightBlobBlood = SDL_CreateTexture(mRenderer,
			SDL_PIXELFORMAT_ABGR8888,
			SDL_TEXTUREACCESS_STREAMING,
			formatedBlobStandardBlood->w, formatedBlobStandardBlood->h);
	SDL_SetTextureBlendMode(rightBlobBlood, SDL_BLENDMODE_BLEND);
	mRightBlobBlood = DynamicColoredTexture(
			rightBlobBlood,
			Color(255, 0, 0));
	SDL_UpdateTexture(rightBlobBlood, nullptr, formatedBlobStandardBlood->pixels, formatedBlobStandardBlood->pitch);

SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
}

RenderManagerSDL::~RenderManagerSDL()
{
	freeResources();
	if (mCameraTexture)
		SDL_DestroyTexture(mCameraTexture);
	SDL_DestroyTexture(mRenderTarget);
	SDL_DestroyRenderer(mRenderer);
	SDL_DestroyWindow(mWindow);
}

void RenderManagerSDL::freeResources()
{
	SDL_DestroyTexture(mOverlayTexture);
	mOverlayTexture = nullptr;

	for(auto& i : mMarker) {
		SDL_DestroyTexture(i);
	}
	SDL_DestroyTexture(mBallArrow);
	mBallArrow = nullptr;

	for(auto& i : mBall)
		SDL_DestroyTexture(i);

	SDL_DestroyTexture(mBallShadow);

	for (unsigned int i = 0; i < mStandardBlob.size(); ++i)
	{
		SDL_FreeSurface(mStandardBlob[i]);
		SDL_FreeSurface(mStandardBlobShadow[i]);
		SDL_DestroyTexture(mLeftBlob[i].mSDLsf);
		SDL_DestroyTexture(mLeftBlobShadow[i].mSDLsf);
		SDL_DestroyTexture(mRightBlob[i].mSDLsf);
		SDL_DestroyTexture(mRightBlobShadow[i].mSDLsf);
	}

	SDL_FreeSurface(mStandardBlobBlood);
	SDL_DestroyTexture(mLeftBlobBlood.mSDLsf);
	SDL_DestroyTexture(mRightBlobBlood.mSDLsf);

	for (unsigned int i = 0; i < mFont.size(); ++i)
	{
		SDL_DestroyTexture(mFont[i]);
		SDL_DestroyTexture(mHighlightFont[i]);
	}

	for(const auto& image : mImageMap) {
		SDL_DestroyTexture(image.second->sdlImage);
		delete image.second;
	}

	mBall.clear();
	mStandardBlob.clear();
	mStandardBlobShadow.clear();
	mLeftBlob.clear();
	mLeftBlobShadow.clear();
	mRightBlob.clear();
	mRightBlobShadow.clear();
	mFont.clear();
	mHighlightFont.clear();
	mImageMap.clear();
	mMissingImages.clear();
	mBackground = nullptr;
}

bool RenderManagerSDL::setBackground(const std::string& filename)
{
	try
	{
		SDL_Surface *tempBackgroundSurface = loadSurface(filename);
		SDL_Texture *tempBackgroundTexture = SDL_CreateTextureFromSurface(mRenderer, tempBackgroundSurface);
		BufferedImage* oldBackground = mImageMap["background"];
		SDL_DestroyTexture(oldBackground->sdlImage);
		delete oldBackground;

		BufferedImage* newImage = new BufferedImage;
		newImage->w = tempBackgroundSurface->w;
		newImage->h = tempBackgroundSurface->h;
		newImage->sdlImage = tempBackgroundTexture;
		SDL_FreeSurface(tempBackgroundSurface);
		mBackground = newImage->sdlImage;
		mImageMap["background"] = newImage;
		mBackgroundName = filename;
	}
	catch (const FileLoadException&)
	{
		return false;
	}
	return true;
}

void RenderManagerSDL::setBlobColor(int player, Color color)
{
	if (color != mBlobColor[player]) {
		mBlobColor[player] = color;
	} else {
		return;
	}

	DynamicColoredTexture* handledBlobBlood;

	if (player == LEFT_PLAYER)
	{
		handledBlobBlood = &mLeftBlobBlood;
	}
	if (player == RIGHT_PLAYER)
	{
		handledBlobBlood = &mRightBlobBlood;
	}

	SDL_Surface* tempSurface = colorSurface(mStandardBlobBlood, mBlobColor[player]);
	SDL_UpdateTexture(handledBlobBlood->mSDLsf, nullptr, tempSurface->pixels, tempSurface->pitch);
	SDL_FreeSurface(tempSurface);
}


void RenderManagerSDL::colorizeBlobs(int player, int frame)
{
	std::vector<DynamicColoredTexture> *handledBlob = nullptr;
	std::vector<DynamicColoredTexture> *handledBlobShadow = nullptr;

	if (player == LEFT_PLAYER)
	{
		handledBlob = &mLeftBlob;
		handledBlobShadow = &mLeftBlobShadow;
	}
	if (player == RIGHT_PLAYER)
	{
		handledBlob = &mRightBlob;
		handledBlobShadow = &mRightBlobShadow;
	}

	if( (*handledBlob)[frame].mColor != mBlobColor[player])
	{
		SDL_Surface* tempSurface = colorSurface(mStandardBlob[frame], mBlobColor[player]);
		SDL_UpdateTexture((*handledBlob)[frame].mSDLsf, nullptr, tempSurface->pixels, tempSurface->pitch);
		SDL_FreeSurface(tempSurface);

		SDL_Surface* tempSurface2 = colorSurface(mStandardBlobShadow[frame], mBlobColor[player]);
		SDL_UpdateTexture((*handledBlobShadow)[frame].mSDLsf, nullptr, tempSurface2->pixels, tempSurface2->pitch);
		SDL_FreeSurface(tempSurface2);

		(*handledBlob)[frame].mColor = mBlobColor[player];
	}
}


void RenderManagerSDL::showShadow(bool shadow)
{
	mShowShadow = shadow;
}

void RenderManagerSDL::drawText(const std::string& text, Vector2 position, unsigned int flags)
{
	drawTextImpl(text, position, flags);
}

void RenderManagerSDL::drawTextImpl(const std::string& text, Vector2 position, unsigned int flags)
{
	const bool small = flags & TF_SMALL_FONT;
	int x = lround(position.x);

	for (auto iter = text.cbegin(); iter != text.cend(); )
	{
		int index = getNextFontIndex(iter);

		if (flags & TF_OBFUSCATE)
			index = FONT_INDEX_ASTERISK;

		// proportional: copy only the glyph's own columns
		const GlyphMetric g = glyphMetric(index);
		SDL_Rect src = {g.left, 0, g.width, FONT_WIDTH_NORMAL};
		SDL_Rect dst;
		dst.x = x;
		dst.y = lround(position.y);
		dst.w = small ? (g.width + 1) / 2 : g.width;
		dst.h = small ? FONT_WIDTH_SMALL : FONT_WIDTH_NORMAL;

		SDL_Texture* tex = (flags & TF_HIGHLIGHT) ? mHighlightFont[index] : mFont[index];
		SDL_RenderCopy(mRenderer, tex, &src, &dst);

		x += glyphAdvance(index, flags);
	}
}

void RenderManagerSDL::drawImage(const std::string& filename, Vector2 position, Vector2 size)
{
	// the menus draw the background as an image centred at (400, 300)
	if (filename == "background" && size == Vector2(0, 0))
	{
		drawBackground();
		return;
	}

	BufferedImage* imageBuffer = mImageMap[filename];

	if (!imageBuffer)
	{
		imageBuffer = new BufferedImage;
		SDL_Surface* tmpSurface = loadSurface(filename);
		SDL_SetColorKey(tmpSurface, SDL_TRUE,
				SDL_MapRGB(tmpSurface->format, 0, 0, 0));
		imageBuffer->sdlImage = SDL_CreateTextureFromSurface(mRenderer, tmpSurface);
		imageBuffer->w = tmpSurface->w;
		imageBuffer->h = tmpSurface->h;
		SDL_FreeSurface(tmpSurface);
		mImageMap[filename] = imageBuffer;
	}

	if (size == Vector2(0,0))
	{
		// No scaling
		const SDL_Rect blitRect = {
			(short)lround(position.x - float(imageBuffer->w) / 2.0),
			(short)lround(position.y - float(imageBuffer->h) / 2.0),
			(short)imageBuffer->w,
			(short)imageBuffer->h
		};
		SDL_RenderCopy(mRenderer, imageBuffer->sdlImage, nullptr, &blitRect);
	}
	else
	{
		// Scaling
		const SDL_Rect blitRect = {
			(short)lround(position.x - float(size.x) / 2.0),
			(short)lround(position.y - float(size.y) / 2.0),
			(short)size.x,
			(short)size.y
		};
		SDL_RenderCopy(mRenderer, imageBuffer->sdlImage, nullptr, &blitRect);
	}

}

void RenderManagerSDL::drawOverlay(float opacity, Vector2 pos1, Vector2 pos2, Color col)
{
	SDL_Rect ovRect;
	ovRect.x = (int)lround(pos1.x);
	ovRect.y = (int)lround(pos1.y);
	ovRect.w = (int)lround(pos2.x - pos1.x);
	ovRect.h = (int)lround(pos2.y - pos1.y);
	SDL_SetTextureAlphaMod(mOverlayTexture, lround(opacity * 255));
	SDL_SetTextureColorMod(mOverlayTexture, col.r, col.g, col.b);

	// a full screen overlay covers the whole (wide) canvas
	const bool fullScreen = ovRect.x <= 0 && ovRect.y <= 0 &&
	                        ovRect.x + ovRect.w >= View::FRAME_W && ovRect.y + ovRect.h >= View::FRAME_H;
	if (fullScreen)
	{
		setFullViewport();
		SDL_RenderCopy(mRenderer, mOverlayTexture, nullptr, nullptr);
		setFrameViewport();
		return;
	}
	SDL_RenderCopy(mRenderer, mOverlayTexture, nullptr, &ovRect);
}

void RenderManagerSDL::requestFrameRate(float fps)
{
#ifdef __ANDROID__
	// ANativeWindow_setFrameRate is API 30+: looked up at run time so the
	// library still loads on older Android versions (minSdk 21)
	using SetFrameRate = int32_t (*)(ANativeWindow*, float, int8_t);
	static SetFrameRate setFrameRate = []() -> SetFrameRate {
		void* lib = dlopen("libandroid.so", RTLD_NOW);
		return lib ? (SetFrameRate)dlsym(lib, "ANativeWindow_setFrameRate") : nullptr;
	}();
	if (!setFrameRate || !mWindow)
		return;
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (SDL_GetWindowWMInfo(mWindow, &info) && info.subsystem == SDL_SYSWM_ANDROID && info.info.android.window)
		setFrameRate(info.info.android.window, fps, 0 /* ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT */);
#else
	(void)fps;
#endif
}

void RenderManagerSDL::drawBlobOf(int player, const Vector2& pos, const Color& col)
{
	const int side = player == RIGHT_PLAYER ? RIGHT_PLAYER : LEFT_PLAYER;
	setBlobColor(side, col);
	colorizeBlobs(side, 0);
	// the size of setBlobLook too (a giant in a scene), grown around the feet
	SDL_Rect position = scaledBlobRect(side, pos, false);
	SDL_Texture* tex = side == RIGHT_PLAYER ? mRightBlob[0].mSDLsf : mLeftBlob[0].mSDLsf;
	SDL_RenderCopy(mRenderer, tex, nullptr, &position);
	drawBlobParts(side, 0, position);
}

void RenderManagerSDL::drawBlob(const Vector2& pos, const Color& col)
{
	SDL_Rect position;
	position.x = (int)lround(pos.x);
	position.y = (int)lround(pos.y);

	static int toDraw = 0;

	setBlobColor(toDraw, col);
	/// \todo this recolores the current frame (0)
	/// + shadows; that's not exactly what we want
	colorizeBlobs(toDraw, 0);


	//  Second dirty workaround in the function to have the right position of blobs in the GUI
	position.x = position.x - (int)(75/2);
	position.y = position.y - (int)(89/2);

	if(toDraw == 1)
	{
		SDL_QueryTexture(mRightBlob[0].mSDLsf, nullptr, nullptr, &position.w, &position.h);
		SDL_RenderCopy(mRenderer, mRightBlob[0].mSDLsf, nullptr, &position);
		drawBlobParts(RIGHT_PLAYER, 0, position);
		toDraw = 0;
	}
	else
	{
		SDL_QueryTexture(mLeftBlob[0].mSDLsf, nullptr, nullptr, &position.w, &position.h);
		SDL_RenderCopy(mRenderer, mLeftBlob[0].mSDLsf, nullptr, &position);
		drawBlobParts(LEFT_PLAYER, 0, position);
		toDraw = 1;
	}
}

void RenderManagerSDL::drawParticle(const Vector2& pos, int player)
{
	SDL_Rect blitRect = {
		(short)lround(pos.x - float(9) / 2.0),
		(short)lround(pos.y - float(9) / 2.0),
		(short)9,
		(short)9,
	};

	DynamicColoredTexture blood = player == LEFT_PLAYER ? mLeftBlobBlood : mRightBlobBlood;

	SDL_RenderCopy(mRenderer, blood.mSDLsf, nullptr, &blitRect);
}

void RenderManagerSDL::refresh()
{
	if (const char* shot = std::getenv("BV_SCREENSHOT"))
	{
		static int frame = 0;
		const char* at = std::getenv("BV_SCREENSHOT_FRAME");
		const int target = at ? std::atoi(at) : 15;
		// a burst: BV_SCREENSHOT_EVERY=n saves every n frames from the target on,
		// BV_SCREENSHOT_COUNT of them (shot_000.bmp, shot_001.bmp, ...), then exits
		const char* every = std::getenv("BV_SCREENSHOT_EVERY");
		const int step = every ? std::max(1, std::atoi(every)) : 0;
		const char* count = std::getenv("BV_SCREENSHOT_COUNT");
		const int shots = count ? std::max(1, std::atoi(count)) : 1;
		++frame;
		if (step && frame >= target && (frame - target) % step == 0 && mRenderTarget)
		{
			const int index = (frame - target) / step;
			std::string file = shot;
			const std::string::size_type dot = file.rfind('.');
			char num[16];
			std::snprintf(num, sizeof num, "_%03d", index);
			file.insert(dot == std::string::npos ? file.size() : dot, num);
			int tw = 800, th = 600;
			SDL_QueryTexture(mRenderTarget, nullptr, nullptr, &tw, &th);
			SDL_SetRenderTarget(mRenderer, mRenderTarget);
			if (SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, tw, th, 32, SDL_PIXELFORMAT_ARGB8888))
			{
				if (SDL_RenderReadPixels(mRenderer, nullptr, SDL_PIXELFORMAT_ARGB8888, surf->pixels, surf->pitch) == 0)
					SDL_SaveBMP(surf, file.c_str());
				SDL_FreeSurface(surf);
			}
			if (index + 1 >= shots)
				std::exit(0);
		}
		if (!step && frame == target && mRenderTarget)
		{
			int tw = 800, th = 600;
			SDL_QueryTexture(mRenderTarget, nullptr, nullptr, &tw, &th);
			SDL_SetRenderTarget(mRenderer, mRenderTarget);
			SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, tw, th, 32, SDL_PIXELFORMAT_ARGB8888);
			if (surf)
			{
				if (SDL_RenderReadPixels(mRenderer, nullptr, SDL_PIXELFORMAT_ARGB8888, surf->pixels, surf->pitch) == 0)
					SDL_SaveBMP(surf, shot);
				SDL_FreeSurface(surf);
			}
			std::exit(0);
		}
	}
#ifdef BLOBBY_CHEATS
	// test builds: BV_RECORD="<command>" pipes every frame (raw BGRA, from
	// BV_RECORD_FRAME on, BV_RECORD_COUNT of them) into the command's stdin,
	// e.g. ffmpeg -f rawvideo -pix_fmt bgra -s {size} -i - out.mp4, then exits.
	// SpeedController: one game step per frame and no frame drop meanwhile
	if (const char* cmd = std::getenv("BV_RECORD"))
	{
		static FILE* pipe = nullptr;
		static int frame = 0;
		static std::vector<unsigned char> pixels;
		const int start = std::getenv("BV_RECORD_FRAME") ? std::atoi(std::getenv("BV_RECORD_FRAME")) : 1;
		const int count = std::getenv("BV_RECORD_COUNT") ? std::atoi(std::getenv("BV_RECORD_COUNT")) : 900;
		extern int g_bvRecordFrame;
		g_bvRecordFrame = frame - start + 2;   // the video frame (0 based) the next step lands in
		if (++frame >= start && mRenderTarget)
		{
			int tw = 800, th = 600;
			SDL_QueryTexture(mRenderTarget, nullptr, nullptr, &tw, &th);
			if (!pipe)
			{
				// {size} in the command becomes the frame size (WxH)
				std::string full = cmd;
				const std::string::size_type at = full.find("{size}");
				if (at != std::string::npos)
					full.replace(at, 6, std::to_string(tw) + "x" + std::to_string(th));
#ifdef _WIN32
				pipe = _popen(full.c_str(), "wb");
#else
				pipe = popen(full.c_str(), "w");
#endif
			}
			pixels.resize((size_t)tw * th * 4);
			SDL_SetRenderTarget(mRenderer, mRenderTarget);
			if (pipe && SDL_RenderReadPixels(mRenderer, nullptr, SDL_PIXELFORMAT_ARGB8888, pixels.data(), tw * 4) == 0)
				std::fwrite(pixels.data(), 1, pixels.size(), pipe);
			if (frame - start + 1 >= count)
			{
				if (pipe)
#ifdef _WIN32
					_pclose(pipe);
#else
					pclose(pipe);
#endif
				std::exit(0);
			}
		}
	}
#endif

	SDL_SetRenderTarget(mRenderer, nullptr);

	// We have a resizeable window
	// Resize renderer if needed
	// TODO: We should catch the resize event
	SDL_Rect renderRect;
	int windowX;
	int windowY;
	SDL_RenderGetViewport(mRenderer, &renderRect);
	SDL_GetWindowSize(mWindow, &windowX, &windowY);
	if (renderRect.w != windowX || renderRect.h != windowY)
	{
		renderRect.w = windowX;
		renderRect.h = windowY;
		SDL_RenderSetViewport(mRenderer, &renderRect);
	}

	SDL_RenderCopy(mRenderer, mRenderTarget, nullptr, nullptr);
	SDL_RenderPresent(mRenderer);

	View::setWindowSize(windowX, windowY);
	if (View::width() != mTargetWidth)
		createRenderTarget();  // screen mode or aspect changed
	// the target stays unbound until the next beginFrame()
}

void RenderManagerSDL::drawBallArrow(float ballX, float ballY)
{
	if (!mBallArrow)
		return;
	// it comes in while the ball leaves the top of the screen (the ball is
	// 64 px): none while more than half of the ball is still in the picture
	const float k = std::min(1.f, std::max(0.f, (16.f - ballY) / 32.f));
	if (k <= 0.f)
		return;
	// a skyball: seen only half of the time (blinks), the receiver must guess
	if (mSkyballMarker && SDL_GetTicks() % 1000 >= 500)
		return;
	SDL_Rect r;
	SDL_QueryTexture(mBallArrow, nullptr, nullptr, &r.w, &r.h);
	r.x = (int)lround(std::min(800.f - r.w / 2.f, std::max(r.w / 2.f, ballX)) - r.w / 2.f);
	r.y = 3;
	SDL_SetTextureAlphaMod(mBallArrow, (Uint8)lround(255 * k));
	SDL_RenderCopy(mRenderer, mBallArrow, nullptr, &r);
}

void RenderManagerSDL::drawGame(const DuelMatchState& gameState)
{
	drawBackground();
	for (const Underlay& u : mUnderlays)
		drawSprite(u.file, u.pos, u.size, u.angle, u.col, u.alpha);
	mUnderlays.clear();

	SDL_Rect position;

	// Ball marker: the arrow over the ball above the screen
	drawBallArrow(gameState.getBallPosition().x, gameState.getBallPosition().y);

	// Mouse marker
	position.y = 590;
	position.x = (int)lround(mMouseMarkerPosition - 2.5);
	position.w = 5;
	position.h = 5;
	SDL_RenderCopy(mRenderer, mMarker[(int)SDL_GetTicks() % 1000 >= 500], nullptr, &position);

	if(mShowShadow)
	{
		// Ball Shadow
		position = ballShadowRect(ballShadowPosition(gameState.getBallPosition()));
		SDL_RenderCopy(mRenderer, mBallShadow, nullptr, &position);

		// Blob shadows (none for an invisible blob, wider for a giant one)
		for (int player = 0; player < MAX_PLAYERS; ++player)
		{
			if (mBlobAlpha[player] < 0.5f)
				continue;
			position = blobShadowRect(blobShadowPosition(gameState.getBlobPosition((PlayerSide)player)));
			const float k = mBlobScale[player];
			if (k != 1.f)
			{
				const int w = (int)std::lround(position.w * k);
				position.x += (position.w - w) / 2;
				position.w = w;
			}
			const int shadowState = int(gameState.getBlobState((PlayerSide)player)) % 5;
			SDL_RenderCopy(mRenderer, (player == LEFT_PLAYER ? mLeftBlobShadow : mRightBlobShadow)[shadowState].mSDLsf,
			               nullptr, &position);
		}
	}

	// Restore the rod
	position.x = 400 - 7;
	position.y = 300;
	SDL_Rect rodPosition;
	rodPosition.x = 400 - 7;
	rodPosition.y = 300;
	rodPosition.w = 14;
	rodPosition.h = 300;
	{
		// same mapping as drawBackground(): frame -> canvas -> background texture
		const SDL_Rect src = backgroundSource();
		int th = 0;
		SDL_QueryTexture(mBackground, nullptr, nullptr, nullptr, &th);
		const double sx = double(src.w) / View::width();
		const double sy = double(th) / View::FRAME_H;
		SDL_Rect rodSource;
		rodSource.x = src.x + (int)std::lround((rodPosition.x + View::offsetX()) * sx);
		rodSource.y = (int)std::lround(rodPosition.y * sy);
		rodSource.w = (int)std::lround(rodPosition.w * sx);
		rodSource.h = (int)std::lround(rodPosition.h * sy);
		SDL_RenderCopy(mRenderer, mBackground, &rodSource, &rodPosition);
	}

	// the divine aura behind the blobs (DivineAura), under the dark one (the ng++: both)
	for (int player = 0; player < MAX_PLAYERS; ++player)
	{
		if (mDivineStrength[player] <= 0.f || mBlobAlpha[player] < 0.5f)
			continue;
		const float k = mBlobScale[player];
		const Vector2 pos = gameState.getBlobPosition((PlayerSide)player);
		DivineAura::back(*this, pos + Vector2(0, 45.f * (1.f - k)), k, SDL_GetTicks() / 1000.f, mDivineColor[player],
		                 mDivineStrength[player]);
	}
	// the dark aura behind the blobs (and behind the ball)
	for (int player = 0; player < MAX_PLAYERS; ++player)
	{
		if (mAuraStrength[player] <= 0.f || mBlobAlpha[player] < 0.5f)
			continue;
		const float k = mBlobScale[player];
		const Vector2 pos = gameState.getBlobPosition((PlayerSide)player);
		// the blob grows around its feet: its centre rises with it
		DarkAura::back(*this, pos + Vector2(0, 45.f * (1.f - k)), k, SDL_GetTicks() / 1000.f, mAuraColor[player],
		               mAuraStrength[player]);
	}
	// the super blob's aura behind the blobs: light (SuperAura)
	for (int player = 0; player < MAX_PLAYERS; ++player)
	{
		if (mSuperStrength[player] <= 0.f || mBlobAlpha[player] < 0.5f)
			continue;
		const float k = mBlobScale[player];
		const Vector2 pos = gameState.getBlobPosition((PlayerSide)player);
		SuperAura::back(*this, pos + Vector2(0, 45.f * (1.f - k)), k, SDL_GetTicks() / 1000.f, mSuperColor[player],
		                mSuperStrength[player]);
	}

	// Drawing the Ball
	int animationState = int(gameState.getBallRotation() / M_PI / 2 * 16) % 16;
	// its pale copies first, behind it (addBallGhost)
	for (const BallGhost& g : mBallGhosts)
	{
		SDL_Texture* tex = mBall[animationState];
		const SDL_Rect r = ballRect(g.pos + mBallOffset);
		SDL_SetTextureColorMod(tex, g.col.r, g.col.g, g.col.b);
		SDL_SetTextureAlphaMod(tex, (Uint8)std::lround(std::max(0.f, std::min(1.f, g.alpha)) * 255));
		SDL_RenderCopy(mRenderer, tex, nullptr, &r);
		SDL_SetTextureColorMod(tex, 255, 255, 255);
		SDL_SetTextureAlphaMod(tex, 255);
		if (g.veil > 0.f)
			drawGlow(g.pos + mBallOffset, 47.f, Color(226, 238, 255), g.veil);
	}
	mBallGhosts.clear();
	position = ballRect(gameState.getBallPosition() + mBallOffset);
	BufferedImage* steel = nullptr;
	if (mHeavyBall)
	{
		char name[32];
		std::snprintf(name, sizeof name, "gfx/heavyball%02d.bmp", animationState + 1);
		steel = getImage(name);
	}
	SDL_RenderCopy(mRenderer, steel ? steel->sdlImage : mBall[animationState], nullptr, &position);

	// update blob colors
	int leftFrame = int(gameState.getBlobState(LEFT_PLAYER)) % 5;
	int rightFrame = int(gameState.getBlobState(RIGHT_PLAYER)) % 5;
	colorizeBlobs(LEFT_PLAYER, leftFrame);
	colorizeBlobs(RIGHT_PLAYER, rightFrame);

	// Drawing the blobs (scaled / translucent while an ability is active)
	const int frames[MAX_PLAYERS] = {leftFrame, rightFrame};
	for (int player = 0; player < MAX_PLAYERS; ++player)
	{
		SDL_Texture* tex = (player == LEFT_PLAYER ? mLeftBlob : mRightBlob)[frames[player]].mSDLsf;
		position = scaledBlobRect(player, gameState.getBlobPosition((PlayerSide)player));
		const Uint8 alpha = (Uint8)std::lround(std::max(0.f, std::min(1.f, mBlobAlpha[player])) * 255);
		// under the dark aura the blob itself darkens a little (DarkAura::BLOB_DARKEN),
		// so the aura reads as wrapping it rather than sitting behind it
		// darker only where the aura itself is drawn (it wraps the blob)
		const float wrap = mBlobAlpha[player] >= 0.5f ? std::max(0.f, std::min(1.f, mAuraStrength[player])) : 0.f;
		const Uint8 dc = (Uint8)std::lround((1.f - (1.f - DarkAura::BLOB_DARKEN) * wrap) * 255);
		SDL_SetTextureColorMod(tex, dc, dc, dc);
		SDL_SetTextureAlphaMod(tex, alpha);
		SDL_RenderCopy(mRenderer, tex, nullptr, &position);
		SDL_SetTextureAlphaMod(tex, 255);
		SDL_SetTextureColorMod(tex, 255, 255, 255);
		drawBlobParts(player, frames[player], position);
		// the dark aura over it: its veil and the eyes of fire in the blob's own hue
		if (mAuraStrength[player] > 0.f && mBlobAlpha[player] >= 0.5f)
		{
			const float k = mBlobScale[player];
			const Vector2 pos = gameState.getBlobPosition((PlayerSide)player);
			DarkAura::front(*this, pos + Vector2(0, 45.f * (1.f - k)), k, SDL_GetTicks() / 1000.f, mAuraColor[player],
			                mAuraStrength[player], mAuraEyes[player]);
		}
		if (mSuperStrength[player] > 0.f && mBlobAlpha[player] >= 0.5f)
		{
			const float k = mBlobScale[player];
			const Vector2 pos = gameState.getBlobPosition((PlayerSide)player);
			SuperAura::front(*this, pos + Vector2(0, 45.f * (1.f - k)), k, SDL_GetTicks() / 1000.f, mSuperColor[player],
			                 mSuperStrength[player]);
		}
		if (mDivineStrength[player] > 0.f && mBlobAlpha[player] >= 0.5f)
		{
			const float k = mBlobScale[player];
			const Vector2 pos = gameState.getBlobPosition((PlayerSide)player);
			DivineAura::front(*this, pos + Vector2(0, 45.f * (1.f - k)), k, SDL_GetTicks() / 1000.f, mDivineColor[player],
			                  mDivineStrength[player]);
		}
	}

	// ninja shadows: a dark, translucent silhouette of the blob (no hat or
	// face parts, so it is never mistaken for the player) with two light eyes
	for (int player = 0; player < MAX_PLAYERS; ++player)
	{
		const BlobClone& c = mBlobClone[player];
		if (!c.visible)
			continue;
		const int frame = int(c.state) % 5;
		colorizeBlobs(player, frame);
		SDL_Texture* tex = (player == LEFT_PLAYER ? mLeftBlob : mRightBlob)[frame].mSDLsf;
		position = scaledBlobRect(player, c.pos, false);
		SDL_SetTextureColorMod(tex, 45, 35, 70);
		SDL_SetTextureAlphaMod(tex, Uint8(215 * c.alpha));
		SDL_RenderCopy(mRenderer, tex, nullptr, &position);
		SDL_SetTextureAlphaMod(tex, 255);
		SDL_SetTextureColorMod(tex, 255, 255, 255);
		// eyes: two narrow light slits
		SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(mRenderer, 225, 215, 255, Uint8(235 * c.alpha));
		const int ew = std::max(4, position.w / 9), eh = std::max(3, position.h / 22);
		const int ey = position.y + position.h * 30 / 100;
		for (int side : {-1, 1})
		{
			SDL_Rect eye = {position.x + position.w / 2 + side * position.w / 7 - ew / 2, ey, ew, eh};
			SDL_RenderFillRect(mRenderer, &eye);
		}
	}
}

void RenderManagerSDL::setBlobClone(int player, bool visible, const Vector2& pos, float state, float alpha)
{
	if (player < 0 || player >= MAX_PLAYERS)
		return;
	mBlobClone[player].visible = visible;
	mBlobClone[player].pos = pos;
	mBlobClone[player].state = state;
	mBlobClone[player].alpha = alpha;
}

void RenderManagerSDL::setBlobLook(int player, float scale, float alpha)
{
	if (player < 0 || player >= MAX_PLAYERS)
		return;
	mBlobScale[player] = scale;
	mBlobAlpha[player] = alpha;
}

void RenderManagerSDL::setBlobSquash(int player, float sx, float sy)
{
	if (player < 0 || player >= MAX_PLAYERS)
		return;
	mBlobSquash[player][0] = sx;
	mBlobSquash[player][1] = sy;
}

/* The camera works on the finished scene: it is copied out of the render
   target and drawn back enlarged. The source rectangle of SDL_RenderCopyF is
   whole pixels, so the fraction is moved into the destination: no jitter in
   a slow camera move. */
void RenderManagerSDL::applyCamera(const Vector2& center, float zoom)
{
	if (mCameraDone || !mRenderTarget || (zoom <= 1.0005f && !mMirror))
		return;
	mCameraDone = true;   // a second one would flip the mirror back
	zoom = std::max(1.f, zoom);
	const int W = mTargetWidth, H = View::FRAME_H;
	if (!mCameraTexture || mCameraWidth != W)
	{
		if (mCameraTexture)
			SDL_DestroyTexture(mCameraTexture);
		mCameraTexture = SDL_CreateTexture(mRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H);
		mCameraWidth = W;
		if (!mCameraTexture)
			return;
		SDL_SetTextureScaleMode(mCameraTexture, SDL_ScaleModeLinear);
	}
	SDL_BlendMode targetBlend;
	SDL_GetTextureBlendMode(mRenderTarget, &targetBlend);
	SDL_SetTextureBlendMode(mRenderTarget, SDL_BLENDMODE_NONE);
	SDL_SetTextureBlendMode(mCameraTexture, SDL_BLENDMODE_NONE);

	SDL_SetRenderTarget(mRenderer, mCameraTexture);
	SDL_RenderSetViewport(mRenderer, nullptr);
	SDL_RenderCopy(mRenderer, mRenderTarget, nullptr, nullptr);
	SDL_SetRenderTarget(mRenderer, mRenderTarget);
	SDL_RenderSetViewport(mRenderer, nullptr);

	// visible part of the canvas, kept inside it
	const float vw = W / zoom, vh = H / zoom;
	const float sx = std::max(0.f, std::min(W - vw, center.x + View::offsetX() - vw / 2));
	const float sy = std::max(0.f, std::min(H - vh, center.y - vh / 2));
	SDL_Rect src;
	src.x = (int)std::floor(sx);
	src.y = (int)std::floor(sy);
	src.w = std::min(W - src.x, (int)std::ceil(vw) + 2);
	src.h = std::min(H - src.y, (int)std::ceil(vh) + 2);
	SDL_FRect dst = {(src.x - sx) * zoom, (src.y - sy) * zoom, src.w * zoom, src.h * zoom};
	if (mMirror)
	{
		// the same view, flipped around the middle of the canvas
		dst.x = W - (dst.x + dst.w);
		SDL_RenderCopyExF(mRenderer, mCameraTexture, &src, &dst, 0.0, nullptr, SDL_FLIP_HORIZONTAL);
	}
	else
		SDL_RenderCopyF(mRenderer, mCameraTexture, &src, &dst);

	SDL_SetTextureBlendMode(mRenderTarget, targetBlend);
	setFrameViewport();
}

SDL_Rect RenderManagerSDL::scaledBlobRect(int player, const Vector2& pos, bool squash)
{
	SDL_Rect r = blobRect(pos);
	const float kx = mBlobScale[player] * (squash ? mBlobSquash[player][0] : 1.f);
	const float ky = mBlobScale[player] * (squash ? mBlobSquash[player][1] : 1.f);
	if (kx == 1.f && ky == 1.f)
		return r;
	// grow around the bottom centre (the feet stay on the ground)
	const int w = (int)std::lround(r.w * kx), h = (int)std::lround(r.h * ky);
	r.x += (r.w - w) / 2;
	r.y += r.h - h;
	r.w = w;
	r.h = h;
	return r;
}
