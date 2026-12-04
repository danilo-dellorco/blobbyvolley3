/*
 * The arena of the transformed emperor (engine: backgrounds/original_dark.bmp):
 * the original Blobby Volley 2 beach of the final (original.bmp, no crowd) graded dark crimson, the
 * sky darker towards the top, with a vignette. Same size and layout, so the
 * net pole and the floor stay where the engine expects them.
 *
 * Usage (JDK 11+):   java tools/assets/EmperorBackground.java
 */
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;
import javax.imageio.ImageIO;

public class EmperorBackground {
    public static void main(String[] args) throws IOException {
        Path dir = Paths.get("assets", "backgrounds");
        BufferedImage src = ImageIO.read(dir.resolve("original.bmp").toFile());
        int w = src.getWidth(), h = src.getHeight();
        BufferedImage out = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int p = src.getRGB(x, y);
                double r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
                double lum = 0.3 * r + 0.59 * g + 0.11 * b;
                // dark at the top (a blood red sky), lighter on the sand
                double top = 1.0 - (double) y / h;
                double dark = 0.55 + 0.25 * (1 - top);
                // vignette
                double dx = (x - w / 2.0) / (w / 2.0), dy = (y - h / 2.0) / (h / 2.0);
                double vig = 1 - 0.45 * Math.min(1, dx * dx * 0.6 + dy * dy * 0.8);
                double k = dark * vig;
                // crimson grade, keeping a little of the original colours
                double nr = (lum * 1.05 + r * 0.15) * k + 18 * top;
                double ng = (lum * 0.22 + g * 0.08) * k;
                double nb = (lum * 0.28 + b * 0.08) * k + 6 * top;
                int ir = (int) Math.max(0, Math.min(255, nr));
                int ig = (int) Math.max(0, Math.min(255, ng));
                int ib = (int) Math.max(0, Math.min(255, nb));
                out.setRGB(x, y, (ir << 16) | (ig << 8) | ib);
            }
        }
        File target = dir.resolve("original_dark.bmp").toFile();
        ImageIO.write(out, "bmp", target);
        System.out.println(target + " " + w + "x" + h);
    }
}
