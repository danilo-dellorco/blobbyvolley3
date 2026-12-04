/*
 * Icons of the settings tabs (engine: gfx/tab_<id>.bmp), in the style of the
 * main menu icons of generate.py: a round badge with an ink rim, a flat
 * colour with a darker lower half and a white glyph. Black is transparent.
 *
 * Usage (JDK 11+):   java tools/assets/TabIcons.java
 * The flat icons go to assets/gfx/; the pixel style ones (32 x 32
 * hard pixels scaled 3x, like its menu icons) to build/pixel/gfx/, from where
 * they are put into assets/themes/pixel.zip as gfx/tab_*.bmp:
 *   cd build/pixel && zip -u ../../assets/themes/pixel.zip gfx/tab_*.bmp
 */
import java.awt.*;
import java.awt.geom.*;
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;

public class TabIcons {
    static final int N = 96, SS = 4;
    static final Color INK = new Color(27, 35, 64), WHITE = new Color(250, 249, 244),
        YELLOW = new Color(255, 198, 46), BLUE = new Color(46, 134, 222);

    interface Glyph { void draw(Graphics2D g, Color base); }

    /// line widths are thicker in the pixel style (they must survive 32 x 32)
    static float strokeScale = 1f;
    static BasicStroke stroke(float w) { return new BasicStroke(w * strokeScale); }
    static BasicStroke stroke(float w, int cap, int join) { return new BasicStroke(w * strokeScale, cap, join); }

    static Graphics2D g2(BufferedImage img) {
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        g.scale(SS, SS);
        return g;
    }

    /** fill white (or \p fill), outline ink */
    static void shape(Graphics2D g, Shape s, Color fill) {
        g.setColor(fill);
        g.fill(s);
        g.setColor(INK);
        g.setStroke(stroke(2.2f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
        g.draw(s);
    }

    static void line(Graphics2D g, double x0, double y0, double x1, double y1, float w) {
        g.setColor(INK);
        g.setStroke(stroke(w, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
        g.draw(new Line2D.Double(x0, y0, x1, y1));
    }

    /** pixel style: 32 x 32 hard pixels (the dominant colour of each 3 x 3
        cell of the 96 x 96 drawing, without anti-aliasing), scaled 3x */
    static final int PIXELS = 32;

    static BufferedImage icon(Color base, Glyph glyph, boolean pixel) {
        BufferedImage big = new BufferedImage(N * SS, N * SS, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = g2(big);
        if (pixel)
            g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_OFF);
        Color dark = new Color((int) (base.getRed() * .78), (int) (base.getGreen() * .78), (int) (base.getBlue() * .78));
        g.setColor(INK);
        g.fill(new Ellipse2D.Double(4, 4, 88, 88));
        g.setColor(base);
        g.fill(new Ellipse2D.Double(8, 8, 80, 80));
        g.setColor(dark);
        g.fill(new Arc2D.Double(8, 8, 80, 80, 200, 180, Arc2D.CHORD));
        g.setColor(base);
        g.fill(new Ellipse2D.Double(14, 12, 68, 68));
        glyph.draw(g, base);
        g.dispose();
        BufferedImage out = new BufferedImage(N, N, BufferedImage.TYPE_INT_RGB);
        if (pixel) {
            int cell = N * SS / PIXELS, k = N / PIXELS;
            for (int cy = 0; cy < PIXELS; cy++)
                for (int cx = 0; cx < PIXELS; cx++) {
                    java.util.Map<Integer, Integer> count = new java.util.HashMap<>();
                    int best = 0, bestN = -1;
                    for (int dy = 0; dy < cell; dy++)
                        for (int dx = 0; dx < cell; dx++) {
                            int p = big.getRGB(cx * cell + dx, cy * cell + dy) & 0xffffff;
                            int c = count.merge(p, 1, Integer::sum);
                            // ink (outlines) wins ties: thin lines stay visible
                            if (c > bestN || (c == bestN && p == (INK.getRGB() & 0xffffff))) {
                                best = p;
                                bestN = c;
                            }
                        }
                    for (int y = 0; y < k; y++)
                        for (int x = 0; x < k; x++)
                            out.setRGB(cx * k + x, cy * k + y, best);
                }
            return out;
        }
        // box filter down to 96 x 96
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                int r = 0, gg = 0, b = 0;
                for (int dy = 0; dy < SS; dy++)
                    for (int dx = 0; dx < SS; dx++) {
                        int p = big.getRGB(x * SS + dx, y * SS + dy);
                        r += (p >> 16) & 255; gg += (p >> 8) & 255; b += p & 255;
                    }
                int n = SS * SS;
                out.setRGB(x, y, ((r / n) << 16) | ((gg / n) << 8) | (b / n));
            }
        return out;
    }

    // ---------------------------------------------------------------- glyphs
    /** game: a volleyball */
    static final Glyph GAME = (g, base) -> {
        // three panels, like the in-game volleyball: white, yellow, blue
        Ellipse2D ball = new Ellipse2D.Double(22, 20, 52, 52);
        shape(g, ball, WHITE);
        g.setClip(ball);
        g.setColor(YELLOW);
        g.fill(new Ellipse2D.Double(42, 6, 52, 52));
        g.setColor(new Color(120, 190, 255));
        g.fill(new Ellipse2D.Double(10, 46, 52, 52));
        g.setColor(INK);
        g.setStroke(stroke(2.2f));
        g.draw(new Ellipse2D.Double(42, 6, 52, 52));
        g.draw(new Ellipse2D.Double(10, 46, 52, 52));
        g.setClip(null);
        g.setStroke(stroke(2.6f));
        g.draw(ball);
    };

    /** audio: a note */
    static final Glyph AUDIO = (g, base) -> {
        Path2D flag = new Path2D.Double();
        flag.moveTo(40, 24); flag.lineTo(70, 18); flag.lineTo(70, 30); flag.lineTo(40, 36); flag.closePath();
        shape(g, flag, YELLOW);
        line(g, 40, 30, 40, 62, 4.5f);
        line(g, 70, 24, 70, 56, 4.5f);
        line(g, 40, 30, 40, 62, 2.0f);
        g.setColor(WHITE);
        g.setStroke(stroke(2f));
        g.draw(new Line2D.Double(40, 32, 40, 61));
        g.draw(new Line2D.Double(70, 26, 70, 55));
        shape(g, new Ellipse2D.Double(24, 56, 18, 13), WHITE);
        shape(g, new Ellipse2D.Double(54, 50, 18, 13), WHITE);
    };

    /** graphics: a picture with a sun and hills */
    static final Glyph GRAPHICS = (g, base) -> {
        RoundRectangle2D frame = new RoundRectangle2D.Double(20, 26, 56, 42, 6, 6);
        shape(g, frame, WHITE);
        g.setClip(frame);
        g.setColor(new Color(120, 200, 255));
        g.fill(new Rectangle2D.Double(20, 26, 56, 42));
        g.setColor(new Color(80, 190, 110));
        g.fill(new Ellipse2D.Double(12, 50, 40, 34));
        g.setColor(new Color(60, 160, 90));
        g.fill(new Ellipse2D.Double(42, 54, 44, 34));
        g.setClip(null);
        shape(g, new Ellipse2D.Double(54, 32, 12, 12), YELLOW);
        g.setColor(INK);
        g.setStroke(stroke(2.6f));
        g.draw(frame);
    };

    /** controls: a gamepad */
    static final Glyph CONTROLS = (g, base) -> {
        Area pad = new Area(new RoundRectangle2D.Double(16, 34, 64, 30, 26, 26));
        pad.add(new Area(new Ellipse2D.Double(14, 42, 26, 28)));
        pad.add(new Area(new Ellipse2D.Double(56, 42, 26, 28)));
        shape(g, pad, WHITE);
        g.setColor(INK);
        // d-pad (thicker in the pixel style)
        double th = 4.5 * strokeScale, len = 14 + 2 * strokeScale;
        g.fill(new Rectangle2D.Double(33 - len / 2, 47.25 - th / 2, len, th));
        g.fill(new Rectangle2D.Double(33 - th / 2, 47.25 - len / 2, th, len));
        shape(g, new Ellipse2D.Double(58, 40, 8, 8), YELLOW);
        shape(g, new Ellipse2D.Double(66, 47, 8, 8), new Color(232, 86, 78));
    };

    /** network: a globe */
    static final Glyph NETWORK = (g, base) -> {
        Ellipse2D globe = new Ellipse2D.Double(22, 20, 52, 52);
        shape(g, globe, WHITE);
        g.setColor(INK);
        g.setStroke(stroke(2.2f));
        g.draw(new Ellipse2D.Double(36, 20, 24, 52));
        g.draw(new Line2D.Double(22, 46, 74, 46));
        g.setClip(globe);
        g.draw(new Arc2D.Double(24, 22, 48, 22, 0, 180, Arc2D.OPEN));
        g.draw(new Arc2D.Double(24, 50, 48, 22, 180, 180, Arc2D.OPEN));
        g.setClip(null);
        g.setStroke(stroke(2.6f));
        g.draw(globe);
    };

    /** more: three dots */
    static final Glyph MORE = (g, base) -> {
        for (int i = 0; i < 3; i++)
            shape(g, new Ellipse2D.Double(23 + i * 19, 39, 13, 13), WHITE);
    };

    /** ninja ability (gfx/ability_ninja.bmp): two blobs, the clone behind a
        bit grey, both with the ninja band over the eyes. Ability icons have a
        flat badge (no darker half), drawn by passing a null glyph base. */
    static void ninjaBlob(Graphics2D g, double x, double y, double w, double h, Color body) {
        Shape blob = new RoundRectangle2D.Double(x, y, w, h, w, h * 1.1);
        shape(g, blob, body);
        g.setClip(blob);
        g.setColor(INK);
        g.fill(new Rectangle2D.Double(x, y + h * 0.26, w, h * 0.2));
        g.setClip(null);
        g.setColor(WHITE);
        double ey = y + h * 0.31, er = w * 0.08;
        g.fill(new Ellipse2D.Double(x + w * 0.28 - er, ey, er * 2, er * 1.3));
        g.fill(new Ellipse2D.Double(x + w * 0.62 - er, ey, er * 2, er * 1.3));
        // the knot of the band
        g.setColor(INK);
        g.setStroke(stroke(3f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
        g.draw(new Line2D.Double(x + w * 0.98, y + h * 0.36, x + w * 1.18, y + h * 0.28));
        g.draw(new Line2D.Double(x + w * 0.98, y + h * 0.36, x + w * 1.16, y + h * 0.48));
    }

    static final Glyph NINJA = (g, base) -> {
        ninjaBlob(g, 18, 28, 34, 42, new Color(190, 190, 200));
        ninjaBlob(g, 36, 30, 38, 48, WHITE);
    };

    static BufferedImage abilityIcon(Color base, Glyph glyph, boolean pixel) {
        // same pipeline as icon(), with the flat ability badge
        BufferedImage img = icon(base, (g, b) -> {
            g.setColor(base);
            g.fill(new Ellipse2D.Double(8, 8, 80, 80));
            glyph.draw(g, base);
        }, pixel);
        return img;
    }

    static void saveBmp(BufferedImage img, Path path) throws IOException {
        int w = img.getWidth(), h = img.getHeight(), row = (w * 3 + 3) & ~3;
        ByteArrayOutputStream px = new ByteArrayOutputStream();
        for (int y = h - 1; y >= 0; y--) {
            for (int x = 0; x < w; x++) {
                int p = img.getRGB(x, y);
                px.write(p & 255); px.write((p >> 8) & 255); px.write((p >> 16) & 255);
            }
            for (int k = w * 3; k < row; k++) px.write(0);
        }
        byte[] data = px.toByteArray();
        try (DataOutputStream o = new DataOutputStream(new BufferedOutputStream(Files.newOutputStream(path)))) {
            o.writeBytes("BM");
            o.writeInt(Integer.reverseBytes(54 + data.length));
            o.writeInt(0);
            o.writeInt(Integer.reverseBytes(54));
            o.writeInt(Integer.reverseBytes(40));
            o.writeInt(Integer.reverseBytes(w));
            o.writeInt(Integer.reverseBytes(h));
            o.writeShort(Short.reverseBytes((short) 1));
            o.writeShort(Short.reverseBytes((short) 24));
            o.writeInt(0);
            o.writeInt(Integer.reverseBytes(data.length));
            o.writeInt(Integer.reverseBytes(2835));
            o.writeInt(Integer.reverseBytes(2835));
            o.writeInt(0);
            o.writeInt(0);
            o.write(data);
        }
    }

    public static void main(String[] args) throws IOException {
        Path gfx = Paths.get("assets", "gfx");
        Object[][] tabs = {
            {"game", new Color(232, 112, 60), GAME},
            {"audio", new Color(150, 104, 220), AUDIO},
            {"graphics", new Color(36, 168, 178), GRAPHICS},
            {"controls", BLUE, CONTROLS},
            {"network", new Color(60, 176, 110), NETWORK},
            {"more", new Color(98, 116, 150), MORE},
        };
        // flat style: gfx/; pixel style: build/pixel/gfx/, to be stored in
        // themes/pixel.zip (see the usage note at the top)
        Path pixelDir = Paths.get("build", "pixel", "gfx");
        Files.createDirectories(pixelDir);
        for (Object[] t : tabs) {
            Path p = gfx.resolve("tab_" + t[0] + ".bmp");
            strokeScale = 1f;
            saveBmp(icon((Color) t[1], (Glyph) t[2], false), p);
            System.out.println(p);
            Path q = pixelDir.resolve("tab_" + t[0] + ".bmp");
            strokeScale = 1.6f;
            saveBmp(icon((Color) t[1], (Glyph) t[2], true), q);
            System.out.println(q);
        }
        // the ninja ability (offensive: red like the other attack powers)
        Color attack = new Color(232, 86, 78);
        strokeScale = 1f;
        saveBmp(abilityIcon(attack, NINJA, false), gfx.resolve("ability_ninja.bmp"));
        strokeScale = 1.4f;
        saveBmp(abilityIcon(attack, NINJA, true), pixelDir.resolve("ability_ninja.bmp"));
        System.out.println("ability_ninja.bmp (flat + pixel)");
    }
}
