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

#include <map>
#include <string>
#include <vector>
#include <SDL.h>

#include "Vector.h"
#include "Color.h"
#include "BlobbyDebug.h"


class BloodManager;
struct DuelMatchState;

// Text definitions
static const int FONT_WIDTH_NORMAL 	=	24;	// Height and width of the normal font.
static const int LINE_SPACER_NORMAL	=	 6;	// Extra space between 2 lines in a normal SelectBox.
static const int FONT_WIDTH_SMALL	=	12;	// Height and width of the small font.
static const int LINE_SPACER_SMALL	=	 3;	// Extra space between 2 lines in a small SelectBox.

static const int FONT_INDEX_ASTERISK=	36; // M.W. : Currently a dot because there is no asterisk yet.


// Text flags (usable for the RenderManager::drawText() flag parameter)
// Just using one byte for now - up to 8 flags.
static const int TF_NORMAL		= 0x00; // 0 == false (backward compatibility for state modules)
static const int TF_HIGHLIGHT	= 0x01; // 1 == true (backward compatibility for state modules)
static const int TF_SMALL_FONT	= 0x02; // Draw a smaller font. (8px instead of 24px)
static const int TF_OBFUSCATE	= 0x04; // Obfuscate the text with asterisks. (for password Editboxes)

// Text Alignment Flags
static const int TF_ALIGN_LEFT	= 0x00;	// Text aligned to the left (default)
static const int TF_ALIGN_CENTER= 0x08;	// Text centered
static const int TF_ALIGN_RIGHT = 0x10;	// Text aligned right



/*! \struct BufferedImage
	\brief image data
	\details couples the raw image data with its size in a way that is
			independent of the used renderer.
*/
struct BufferedImage : public ObjectCounter<BufferedImage>
{
	int w;
	int h;
	union
	{
		SDL_Texture* sdlImage;
		unsigned glHandle;
	};
};


/*! \class RenderManager
	\brief class for managing rendering
	\details
	This rendering class reduces all drawing stuff to a few calls
	to refresh the objects states. It also abstracts from specific
	graphics APIs.
	The following implementations are planned (ordered by importance)

	RenderManagerSDL:
	 Uses standard SDL blits for drawing. It depends on precomputed
	 rotated sprites and colors the blobs manually.
	 Its fixed to the traditional resolution 800x600.
	RenderManagerGL2D:
	 This manager relies on OpenGL to accelerate 2D drawing on systems
	 like Linux/X11 where SDL acceleration is difficult. It rotates and
	 colors its sprites in realtime, but still uses 2D graphics.
	RenderManagerGL3D:
     The GL3D is the top-end RenderManager. It uses newly created meshes
     and therefore supports vertex morphing for the blobs. It makes use
     of OpenGL to present special effects like per-pixel-lighting,
     stencil shadows, motion blur, and much more. It will requiere
     OpenGL 2.0 compliant graphics hardware.

	\todo This classes need a complete rework! They include far too much information about the actual game.
*/
class RenderManager : public ObjectCounter<RenderManager>
{
	public:
		virtual ~RenderManager();

		static std::unique_ptr<RenderManager> createRenderManagerSDL();
		static std::unique_ptr<RenderManager> createRenderManagerGL2D();
		static std::unique_ptr<RenderManager> createRenderManagerNull();

		Color getOscillationColor() const;
		BloodManager& getBlood();

		// This swaps the screen buffers and should be called
		// after all draw calls
		virtual void refresh() {};

		// Frame bracket of the main loop: draw calls happen between them. The
		// SDL renderer binds its render target only in between, so that the
		// GL context is never touched outside the frame (see RenderManagerSDL).
		virtual void beginFrame() { mBloodDrawnThisFrame = false; }
		virtual void endFrame() {}

		bool isBloodDrawnThisFrame() const { return mBloodDrawnThisFrame; }
		void setBloodDrawnThisFrame(bool drawn) { mBloodDrawnThisFrame = drawn; }

		// Init with the desired Resolution.
		// Note: It is not guaranteed that this resolution will be selected
		virtual void init(int xResolution, int yResolution, bool fullscreen) {};

		// Set a background image by filename
		// Note: There is a default, you don't need to do this
		// Returns true on success
		virtual bool setBackground(const std::string& filename) { return true; };

		// Blob customisation: overlay sprites drawn untinted on top of the blob
		// of \p player. Each entry is a path prefix completed with the
		// animation frame, e.g. "gfx/blob/eyes_round_" -> "..._3.bmp".
		virtual void setBlobParts(int player, const std::vector<std::string>& parts) {};

		// effects for special abilities (drawn immediately, frame coordinates)
		/// soft additive glow (gfx/fx_glow.bmp) of \p radius, tinted \p col
		virtual void drawGlow(const Vector2& pos, float radius, const Color& col, float intensity) {};
		/// flat effect sprite (gfx/fx_*.bmp: white fill, ink outline) centred at
		/// \p pos, \p size px wide, turned by \p angle degrees, the fill tinted \p col
		virtual void drawSprite(const std::string& file, const Vector2& pos, float size, float angle,
		                        const Color& col, float alpha) {};
		/// like drawSprite, added as light (additive blending): the super aura
		virtual void drawSpriteAdd(const std::string& file, const Vector2& pos, float size, float angle,
		                           const Color& col, float alpha) { drawSprite(file, pos, size, angle, col, alpha); }
		/// like drawSprite, the sprite's brightness as its opacity: a glow of
		/// \p col that keeps its colour on a light background too (additive
		/// light goes white there)
		virtual void drawSpriteTint(const std::string& file, const Vector2& pos, float size, float angle,
		                            const Color& col, float alpha) { drawSprite(file, pos, size, angle, col, alpha); }
		/// the dark aura (DarkAura) drawn behind a blob in drawGame: \p strength
		/// 0..1 (0 = none), \p blob the blob's colour (it tints the smoke)
		void setBlobAura(int player, float strength, const Color& blob)
		{
			mAuraStrength[player] = strength;
			mAuraColor[player] = blob;
		}
		/// which eyes of the dark aura burn (DarkAura::EYE_LEFT | EYE_RIGHT, the
		/// default): a freed one shows the blob's own eye (the ng++ champion)
		void setBlobAuraEyes(int player, int eyes) { mAuraEyes[player] = eyes; }
		/// the super blob's aura (SuperAura) drawn around a blob in drawGame:
		/// \p strength 0..1 (0 = none), \p blob the blob's colour (it tints the light)
		void setBlobSuperAura(int player, float strength, const Color& blob)
		{
			mSuperStrength[player] = strength;
			mSuperColor[player] = blob;
		}
		/// the divine aura (DivineAura) drawn around a blob in drawGame: \p
		/// strength 0..1 (0 = none), \p blob the blob's colour (a trace of its hue)
		void setBlobDivineAura(int player, float strength, const Color& blob)
		{
			mDivineStrength[player] = strength;
			mDivineColor[player] = blob;
		}
		/// an effect sprite (like drawSprite) drawn by the next drawGame right
		/// over the background, behind the net, the ball and the blobs (the
		/// dark self's black wind); the list empties with that drawGame
		void addUnderlay(const std::string& file, const Vector2& pos, float size, float angle, const Color& col, float alpha)
		{
			mUnderlays.push_back(Underlay{file, pos, size, angle, col, alpha});
		}
		/// a pale copy of the ball drawn by the next drawGame right behind the
		/// ball (the float's afterimages): the ball's frame tinted \p col at
		/// \p alpha, under a white glow of \p veil (washed out); the list
		/// empties with that drawGame
		void addBallGhost(const Vector2& pos, const Color& col, float alpha, float veil)
		{
			mBallGhosts.push_back(BallGhost{pos, col, alpha, veil});
		}
		/// translucent copy of a blob (first animation frame) at \p pos
		virtual void drawBlobGhost(int player, const Vector2& pos, float alpha) {};
		/// size (around the feet) and opacity of a blob in drawGame(), special abilities
		virtual void setBlobLook(int player, float scale, float alpha) {};
		/// draw the ball as a steel ball (heavy ball ability, gfx/heavyballNN.bmp)
		virtual void setHeavyBall(bool heavy) {};
		/// the arrow over the ball above the screen blinks (slowly): a skyball is in the air
		virtual void setSkyballMarker(bool sky) {};
		/// squash and stretch of a blob in drawGame() (impact effects), 1 = none;
		/// around the feet like setBlobLook
		virtual void setBlobSquash(int player, float sx, float sy) {};
		/// visual offset of the ball in drawGame() (e.g. strike shake), (0,0) = none
		virtual void setBallOffset(const Vector2& offset) {};
		/// camera of the game scene (screen shake, final cinematic): what was
		/// drawn since the frame began is shown \p zoom times larger around
		/// \p center (frame coordinates, kept inside the canvas). Called after
		/// the world and its effects, before the HUD (IMGUI::end) is drawn.
		virtual void applyCamera(const Vector2& center, float zoom) {};
		/// the game scene is shown mirrored (a LAN player who plays on the other
		/// side than in the match): applyCamera() flips it, also without zoom.
		/// At most one camera a frame
		virtual void setMirror(bool mirror) {};

		// Reloads every texture from the file system, e.g. after the graphic
		// style (theme archive mounted in front of the base data) changed.
		// Window and renderer are kept.
		virtual void reloadGraphics() {};

		// Colors the standard blob image, which are red and green by default
		virtual void setBlobColor(int player, Color color) {};

		virtual void showShadow(bool shadow) {};

		void setMouseMarker(float position);

		// This simply draws the given text with its top left corner at the
		// given position and doesn't care about line feeds.
		virtual void drawText(const std::string& text, Vector2 position, unsigned int flags = TF_NORMAL) {};

		// This loads and draws an image by name
		// The according Surface is automatically colorkeyed
		// The image is centered around position
		virtual void drawImage(const std::string& filename, Vector2 position, Vector2 size = Vector2(0,0)) {};

		// This draws a greyed-out area
		virtual void drawOverlay(float opacity, Vector2 pos1, Vector2 pos2, Color col = Color(0,0,0)) {}

		// Draws a blob
		virtual void drawBlob(const Vector2& pos, const Color& col){};
		/// ninja ability: a clone of a player's blob drawn with the game (set
		/// every frame; \p state is the animation state like getBlobState)
		virtual void setBlobClone(int player, bool visible, const Vector2& pos, float state, float alpha = 1.f) {}

		/// asks the display for this refresh rate (Android 11+: without it a
		/// game is held at 60 Hz); call again after the window comes back
		virtual void requestFrameRate(float fps) {}

		// Draws the blob of one side (its colour and parts)
		virtual void drawBlobOf(int player, const Vector2& pos, const Color& col) { drawBlob(pos, col); }

		// Draws the game
		virtual void drawGame(const DuelMatchState& gameState) = 0;

		// Enables particle drawing
		virtual void startDrawParticles() {};
		//Draw blood particle
		virtual void drawParticle(const Vector2& pos, int player){};
		// Finishes drawing particles
		virtual void endDrawParticles() {};

		// This function may be useful for displaying framerates
		void setTitle(const std::string& title);

		// Returns the window
		SDL_Window* getWindow();

		// --- proportional text ------------------------------------------
		// Glyph metrics are measured when the font is loaded (non-black
		// columns of each 24x24 glyph). All layout code (IMGUI, states) must
		// use these instead of assuming FONT_WIDTH_NORMAL per character.

		/// width in pixels of \p text drawn with \p flags (TF_SMALL_FONT halves it)
		static int textWidth(const std::string& text, unsigned int flags = TF_NORMAL);

		// --- ball sets ---------------------------------------------------
		// "default" = gfx/ball01..16.bmp, any other set = gfx/ball_<name>_01..16.bmp.
		// Takes effect on the next (re)load of the graphics.
		static constexpr const char* BALL_CONFIG_KEY = "ball";
		static constexpr const char* DEFAULT_BALL = "default";
		static void setBallSet(const std::string& name);
		static const std::string& ballSet();
		/// file of animation frame 1..16 of the current set
		static std::string ballFile(int frame);
		/// "default" followed by the sets found in gfx/
		static std::vector<std::string> availableBallSets();
		/// width of the first \p bytes bytes of \p text
		static int textWidthPrefix(const std::string& text, std::size_t bytes, unsigned int flags = TF_NORMAL);
		/// byte offset in \p text closest to the pixel offset \p x (for editbox cursors)
		static std::size_t byteOffsetAt(const std::string& text, int x, unsigned int flags = TF_NORMAL);

		// Returns index for ? on unknown char
		static int getNextFontIndex(std::string::const_iterator& iter);

		static constexpr int GLYPH_COUNT = 59;
		static constexpr int GLYPH_SPACING = 2;   ///< px between glyphs (normal font)
		struct GlyphMetric { int left = 0; int width = FONT_WIDTH_NORMAL; };
	protected:
		RenderManager();
		static void setGlyphMetric(int index, int left, int width);
		static GlyphMetric glyphMetric(int index);
		static int glyphAdvance(int index, unsigned int flags);
		SDL_Surface* highlightSurface(SDL_Surface* surface, int luminance);
		SDL_Surface* loadSurface(const std::string& filename);
		SDL_Surface* createEmptySurface(unsigned int width, unsigned int height);

		SDL_Window* mWindow;

		Vector2 blobShadowPosition(const Vector2& position);
		Vector2 ballShadowPosition(const Vector2& position);

		SDL_Rect blobRect(const Vector2& position);
		SDL_Rect blobShadowRect(const Vector2& position);
		SDL_Rect ballRect(const Vector2& position);
		SDL_Rect ballShadowRect(const Vector2& position);

		std::map<std::string, BufferedImage*> mImageMap;
		float mAuraStrength[2] = {0.f, 0.f};   ///< setBlobAura (per player)
		int mAuraEyes[2] = {3, 3};             ///< setBlobAuraEyes (per player)
		float mSuperStrength[2] = {0.f, 0.f};  ///< setBlobSuperAura (per player)
		Color mSuperColor[2];
		float mDivineStrength[2] = {0.f, 0.f}; ///< setBlobDivineAura (per player)
		Color mDivineColor[2];
		struct Underlay
		{
			std::string file;
			Vector2 pos;
			float size, angle;
			Color col;
			float alpha;
		};
		std::vector<Underlay> mUnderlays;      ///< addUnderlay
		struct BallGhost
		{
			Vector2 pos;
			Color col;
			float alpha, veil;
		};
		std::vector<BallGhost> mBallGhosts;    ///< addBallGhost
		Color mAuraColor[2];

		float mMouseMarkerPosition;

		bool mBloodDrawnThisFrame = false;

	private:
		std::unique_ptr<BloodManager> mBloodMgr;
};
