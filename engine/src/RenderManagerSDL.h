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

#pragma once

#include <SDL.h>
#include <set>
#include <string>
#include <vector>

#include "RenderManager.h"
#include "Global.h"

/*! \class RenderManagerSDL
	\brief Render Manager on top of SDL
	\details This render manager uses SDL for all drawing operations. This means it is
			highly portable, but somewhat slow (e.g. when doing morphing blobs).
*/
class RenderManagerSDL : public RenderManager
{
	public:
		RenderManagerSDL();
		~RenderManagerSDL();

		void init(int xResolution, int yResolution, bool fullscreen) override;
		void refresh() override;
		void beginFrame() override;
		void endFrame() override;

		bool setBackground(const std::string& filename) override;
		void reloadGraphics() override;
		void setBlobParts(int player, const std::vector<std::string>& parts) override;
		void drawGlow(const Vector2& pos, float radius, const Color& col, float intensity) override;
		void drawBlobGhost(int player, const Vector2& pos, float alpha) override;
		void drawSprite(const std::string& file, const Vector2& pos, float size, float angle,
		                const Color& col, float alpha) override;
		void drawSpriteAdd(const std::string& file, const Vector2& pos, float size, float angle,
		                const Color& col, float alpha) override;
		void drawSpriteTint(const std::string& file, const Vector2& pos, float size, float angle,
		                const Color& col, float alpha) override;
		void setBlobLook(int player, float scale, float alpha) override;
		void setHeavyBall(bool heavy) override { mHeavyBall = heavy; }
		void setSkyballMarker(bool sky) override { mSkyballMarker = sky; }
		void setBlobSquash(int player, float sx, float sy) override;
		void setBallOffset(const Vector2& offset) override { mBallOffset = offset; }
		void applyCamera(const Vector2& center, float zoom) override;
		void setMirror(bool mirror) override { mMirror = mirror; }
		void setBlobColor(int player, Color color) override;
		void showShadow(bool shadow) override;

		void drawText(const std::string& text, Vector2 position, unsigned int flags = TF_NORMAL) override;
		void drawImage(const std::string& filename, Vector2 position, Vector2 size) override;
		void drawOverlay(float opacity, Vector2 pos1, Vector2 pos2, Color col) override;
		void drawBlob(const Vector2& pos, const Color& col) override;
		void drawBlobOf(int player, const Vector2& pos, const Color& col) override;
		void requestFrameRate(float fps) override;
		void setBlobClone(int player, bool visible, const Vector2& pos, float state, float alpha = 1.f) override;
		void drawParticle(const Vector2& pos, int player) override;
		void drawGame(const DuelMatchState& gameState) override;

	private:
		struct DynamicColoredTexture
		{
			// constructors
			// start surface is expected to have color 0xffffff
			DynamicColoredTexture() : mSDLsf(nullptr), mColor(255, 255, 255) {};
			explicit DynamicColoredTexture(SDL_Texture* sf) : mSDLsf(sf), mColor(255, 255, 255) {};

			DynamicColoredTexture(SDL_Texture* sf, Color c) : mSDLsf(sf), mColor(c) {};

			SDL_Texture* mSDLsf;
			Color mColor;
		};


		SDL_Texture* mBackground;
		SDL_Texture* mBallShadow;
		SDL_Texture* mMarker[2];
		SDL_Texture* mBallArrow = nullptr;   ///< the ball above the screen: a yellow arrow, dark rim
		bool mSkyballMarker = false;
		void drawBallArrow(float ballX, float ballY);

		std::vector<SDL_Texture*> mBall;
		std::vector<SDL_Surface*> mStandardBlob;
		std::vector<SDL_Surface*> mStandardBlobShadow;
		SDL_Surface* mStandardBlobBlood;
		std::vector<DynamicColoredTexture> mLeftBlob;
		std::vector<DynamicColoredTexture> mLeftBlobShadow;
		DynamicColoredTexture mLeftBlobBlood;

		std::vector<DynamicColoredTexture> mRightBlob;
		std::vector<DynamicColoredTexture> mRightBlobShadow;
		DynamicColoredTexture mRightBlobBlood;

		std::vector<SDL_Texture*> mFont;
		std::vector<SDL_Texture*> mHighlightFont;

		SDL_Texture* mOverlayTexture = nullptr;

		SDL_Renderer* mRenderer = nullptr;

		bool mShowShadow;

		// Store color for caching
		Color mBlobColor[MAX_PLAYERS];

		// Rendertarget to make windowmode resizeable
		SDL_Texture* mRenderTarget = nullptr;

		// colors a surface
		// the returned SDL_Surface* is already converted into DisplayFormat
		SDL_Surface* colorSurface(SDL_Surface *surface, Color color);

		void drawTextImpl(const std::string& text, Vector2 position, unsigned int flags);
		void colorizeBlobs(int player, int frame);

		// wide screen: canvas View::width() x 600, the 800x600 frame centred
		int mTargetWidth = 0;
		void createRenderTarget();
		void setFrameViewport();
		void setFullViewport();
		SDL_Rect backgroundSource() const;
		void drawBackground();

		// blob customisation
		std::vector<std::string> mBlobParts[MAX_PLAYERS];
		float mBlobScale[MAX_PLAYERS] = {1.f, 1.f};
		bool mHeavyBall = false;
		struct BlobClone { bool visible = false; Vector2 pos; float state = 0.f; float alpha = 1.f; };
		BlobClone mBlobClone[MAX_PLAYERS];
		float mBlobAlpha[MAX_PLAYERS] = {1.f, 1.f};
		float mBlobSquash[MAX_PLAYERS][2] = {{1.f, 1.f}, {1.f, 1.f}};
		Vector2 mBallOffset{0.f, 0.f};
		SDL_Rect scaledBlobRect(int player, const Vector2& pos, bool squash = true);
		bool mMirror = false;
		bool mCameraDone = false;   ///< applyCamera() ran in this frame
		// copy of the scene for applyCamera() (a target cannot be read while bound)
		SDL_Texture* mCameraTexture = nullptr;
		int mCameraWidth = 0;
		std::set<std::string> mMissingImages;   ///< files that failed to load (not retried)
		BufferedImage* getImage(const std::string& filename);  ///< cached, nullptr if missing
		void drawBlobParts(int player, int frame, const SDL_Rect& blob);

		// texture lifetime, split from init() so the graphics can be reloaded
		void loadResources();
		void freeResources();

		// currently selected background, restored by reloadGraphics()
		std::string mBackgroundName = "backgrounds/strand2.bmp";
};

