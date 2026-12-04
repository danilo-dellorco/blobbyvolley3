/*
 * Background music of Blobby Volley Enhanced, synthesised from scratch.
 *
 * Usage (JDK 11+, no build step):   java tools/assets/Music.java
 * Writes assets/sounds/music_menu.wav and music_match.wav:
 * 22.05 kHz, mono, 16 bit, seamless loops (notes that ring past the end
 * wrap around to the start). The engine converts them to the device format.
 *
 *  - menu:  96 bpm, F major, relaxed beach tune: steel drum melody,
 *           marimba arpeggios, round bass, light percussion.
 *  - match: 128 bpm, A minor, driving: square-wave lead, 16th arpeggios,
 *           eighth-note bass, four-on-the-floor drums.
 *  - boss:  140 bpm, D minor with a phrygian E flat, tense: 16th ostinato
 *           bass, staccato string stabs, toms, a dark lead from bar 5.
 *  - emperor: 66 bpm, C minor with a Neapolitan D flat, the final boss:
 *           drone, synth choir, church organ, tolling bell, timpani and a
 *           heartbeat; the organ melody enters halfway.
 *  - triumph: 104 bpm, C major, the emperor beaten: brass fanfare, choir,
 *           strings, bells, timpani and a march snare.
 */
import java.io.*;
import java.nio.file.*;
import java.util.Random;

public class Music {
    static final int RATE = 22050;

    // ------------------------------------------------------------------ track
    static class Track {
        final float[] buf;
        final double bpm;
        double highPass = 0;   // Hz, 0 = off: cuts what a phone speaker cannot play
        Track(double bpm, int bars) {
            this.bpm = bpm;
            buf = new float[(int) Math.round(bars * 4 * 60.0 / bpm * RATE)];
        }
        double beat() { return 60.0 / bpm; }
        int at(double beats) { return (int) Math.round(beats * beat() * RATE); }
        /** add a sample, wrapping around the loop */
        void add(int i, double v) { buf[Math.floorMod(i, buf.length)] += (float) v; }
    }

    static double hz(int midi) { return 440.0 * Math.pow(2, (midi - 69) / 12.0); }

    // ------------------------------------------------------------ instruments
    interface Voice { double sample(double t, double f, double len); }

    /** play a note: start and length in beats */
    static void note(Track tr, Voice v, double start, double len, int midi, double gain, double tail) {
        double f = hz(midi), seconds = len * tr.beat() + tail;
        int s0 = tr.at(start), n = (int) (seconds * RATE);
        double lenS = len * tr.beat();
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            tr.add(s0 + i, gain * v.sample(t, f, lenS));
        }
    }

    /** soft attack, hold for the note, exponential release */
    static double adsr(double t, double len, double attack, double decay, double sustain, double release) {
        double a = t < attack ? t / attack : 1;
        double d = t < attack ? 1 : sustain + (1 - sustain) * Math.exp(-(t - attack) / decay);
        double r = t < len ? 1 : Math.exp(-(t - len) / release);
        return a * d * r;
    }

    static final Voice STEEL = (t, f, len) -> {
        double e = adsr(t, len, 0.004, 0.25, 0.35, 0.12);
        double w = 2 * Math.PI * f * t;
        return e * (Math.sin(w) + 0.45 * Math.sin(2 * w) * Math.exp(-t * 6) + 0.18 * Math.sin(3.01 * w) * Math.exp(-t * 9));
    };

    static final Voice MARIMBA = (t, f, len) -> {
        double w = 2 * Math.PI * f * t;
        return Math.exp(-t * 7) * (Math.sin(w) + 0.25 * Math.sin(4 * w) * Math.exp(-t * 30));
    };

    static final Voice ROUND_BASS = (t, f, len) -> {
        double e = adsr(t, len, 0.006, 0.3, 0.6, 0.06);
        double p = (f * t) % 1.0;
        double tri = 4 * Math.abs(p - 0.5) - 1;
        return e * (0.7 * tri + 0.5 * Math.sin(2 * Math.PI * f * t));
    };

    static final Voice SQUARE_LEAD = (t, f, len) -> {
        double e = adsr(t, len, 0.005, 0.18, 0.55, 0.08);
        double vib = t > 0.15 ? 1 + 0.004 * Math.sin(2 * Math.PI * 5.5 * t) : 1;
        double p = (f * vib * t) % 1.0;
        double sq = p < 0.25 ? 1 : -1;
        // a second, slightly detuned voice: fatter, less buzzy
        double p2 = (f * 1.004 * t) % 1.0;
        double sq2 = p2 < 0.5 ? 1 : -1;
        return e * (0.55 * sq + 0.35 * sq2);
    };

    static final Voice ARP = (t, f, len) -> {
        double p = (f * t) % 1.0;
        double sq = p < 0.5 ? 1 : -1;
        return Math.exp(-t * 14) * (0.6 * sq + 0.4 * Math.sin(2 * Math.PI * f * t));
    };

    static final Voice SAW_BASS = (t, f, len) -> {
        double e = adsr(t, len, 0.003, 0.08, 0.7, 0.03);
        double p = (f * t) % 1.0;
        return e * (0.6 * (2 * p - 1) + 0.6 * Math.sin(2 * Math.PI * f * t));
    };

    // ------------------------------------------------------------------ drums
    static final Random RNG = new Random(7);

    static void kick(Track tr, double beat, double gain) {
        int s0 = tr.at(beat), n = (int) (0.3 * RATE);
        double phase = 0;
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            double f = 45 + 95 * Math.exp(-t * 28);
            phase += 2 * Math.PI * f / RATE;
            tr.add(s0 + i, gain * Math.exp(-t * 11) * Math.sin(phase));
        }
    }

    static void snare(Track tr, double beat, double gain) {
        int s0 = tr.at(beat), n = (int) (0.22 * RATE);
        double lp = 0;
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            lp += 0.55 * (RNG.nextDouble() * 2 - 1 - lp);
            double body = Math.sin(2 * Math.PI * 185 * t) * Math.exp(-t * 30);
            tr.add(s0 + i, gain * (0.8 * lp * Math.exp(-t * 18) + 0.6 * body));
        }
    }

    static void hat(Track tr, double beat, double gain, double decay) {
        int s0 = tr.at(beat), n = (int) (Math.min(0.4, 5 / decay) * RATE);
        double prev = 0;
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            double x = RNG.nextDouble() * 2 - 1;
            double hp = x - prev;   // crude high pass
            prev = x;
            tr.add(s0 + i, gain * 0.5 * hp * Math.exp(-t * decay));
        }
    }

    static void shaker(Track tr, double beat, double gain) {
        int s0 = tr.at(beat), n = (int) (0.09 * RATE);
        double prev = 0;
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            double x = RNG.nextDouble() * 2 - 1;
            double hp = x - prev;
            prev = x;
            double env = Math.min(1, t / 0.02) * Math.exp(-t * 40);
            tr.add(s0 + i, gain * 0.5 * hp * env);
        }
    }

    // ------------------------------------------------------------------ menu
    // chords: root (midi) and the triad
    static final int[][] MENU_CHORDS = {
        {53, 65, 69, 72}, {50, 62, 65, 69}, {46, 58, 62, 65}, {48, 60, 64, 67},   // F Dm Bb C
        {53, 65, 69, 72}, {50, 62, 65, 69}, {46, 58, 62, 65}, {48, 60, 64, 67},
        {43, 55, 58, 62}, {48, 60, 64, 67}, {45, 57, 60, 64}, {50, 62, 65, 69},   // Gm C Am Dm
        {46, 58, 62, 65}, {48, 60, 64, 67}, {53, 65, 69, 72}, {48, 60, 64, 67},   // Bb C F C
    };
    // melody: {bar, beat, length, midi}
    static final double[][] MENU_MELODY = {
        {0, 0, 1, 72}, {0, 1, .5, 69}, {0, 1.5, .5, 72}, {0, 2, 1.5, 77}, {0, 3.5, .5, 76},
        {1, 0, 1, 74}, {1, 1, .5, 72}, {1, 1.5, .5, 69}, {1, 2, 2, 74},
        {2, 0, .5, 74}, {2, .5, .5, 77}, {2, 1, .5, 74}, {2, 1.5, .5, 70}, {2, 2, 1, 72}, {2, 3, 1, 74},
        {3, 0, 1.5, 76}, {3, 1.5, .5, 72}, {3, 2, 2, 67},
        {4, 0, 1, 72}, {4, 1, .5, 69}, {4, 1.5, .5, 72}, {4, 2, 1, 77}, {4, 3, 1, 79},
        {5, 0, 1.5, 81}, {5, 1.5, .5, 79}, {5, 2, 1, 77}, {5, 3, 1, 74},
        {6, 0, .5, 77}, {6, .5, .5, 74}, {6, 1, 1, 70}, {6, 2, .5, 72}, {6, 2.5, .5, 74}, {6, 3, 1, 76},
        {7, 0, 2, 79}, {7, 2, 1, 76}, {7, 3, 1, 72},
        {8, 0, 1, 74}, {8, 1, 1, 70}, {8, 2, 1, 67}, {8, 3, 1, 70},
        {9, 0, 1.5, 72}, {9, 1.5, .5, 76}, {9, 2, 2, 79},
        {10, 0, 1, 81}, {10, 1, .5, 79}, {10, 1.5, .5, 76}, {10, 2, 2, 72},
        {11, 0, 1, 77}, {11, 1, .5, 76}, {11, 1.5, .5, 74}, {11, 2, 2, 69},
        {12, 0, .5, 70}, {12, .5, .5, 74}, {12, 1, 1, 77}, {12, 2, 1, 74}, {12, 3, 1, 77},
        {13, 0, 1, 76}, {13, 1, 1, 79}, {13, 2, .5, 76}, {13, 2.5, .5, 74}, {13, 3, 1, 72},
        {14, 0, 3, 77},
        {15, 0, 1, 76}, {15, 1, 1, 74}, {15, 2, 1, 72}, {15, 3, 1, 67},
    };

    static Track menu() {
        Track tr = new Track(96, 16);
        for (int bar = 0; bar < 16; bar++) {
            int[] c = MENU_CHORDS[bar];
            double b0 = bar * 4;
            // bass: root on 1, fifth-ish hop on 2.5, root on 3
            note(tr, ROUND_BASS, b0, 1.4, c[0], 0.42, 0.1);
            note(tr, ROUND_BASS, b0 + 1.5, 0.5, c[0] + 12, 0.25, 0.08);
            note(tr, ROUND_BASS, b0 + 2, 1.4, c[0], 0.38, 0.1);
            note(tr, ROUND_BASS, b0 + 3.5, 0.5, c[0] + 7, 0.25, 0.08);
            // marimba arpeggio in eighths
            int[] pattern = {1, 2, 3, 2, 1, 3, 2, 3};
            for (int k = 0; k < 8; k++)
                note(tr, MARIMBA, b0 + k * 0.5, 0.5, c[pattern[k]] + (k == 5 ? 12 : 0), 0.17, 0.4);
            // percussion
            kick(tr, b0, 0.55);
            kick(tr, b0 + 2, 0.45);
            snare(tr, b0 + 1, 0.16);
            snare(tr, b0 + 3, 0.16);
            for (int k = 0; k < 16; k++)
                shaker(tr, b0 + k * 0.25, k % 2 == 0 ? 0.10 : 0.06);
        }
        for (double[] m : MENU_MELODY)
            note(tr, STEEL, m[0] * 4 + m[1], m[2], (int) m[3], 0.30, 0.25);
        return tr;
    }

    // ----------------------------------------------------------------- match
    static final int[][] MATCH_CHORDS = {
        {45, 69, 72, 76}, {41, 65, 69, 72}, {48, 67, 72, 76}, {43, 67, 71, 74},   // Am F C G
    };
    static final double[][] PHRASE_1 = {
        {0, 0, .5, 76}, {0, .5, .5, 76}, {0, 1, 1, 81}, {0, 2, .5, 79}, {0, 2.5, .5, 76}, {0, 3, 1, 74},
        {1, 0, .5, 72}, {1, .5, .5, 74}, {1, 1, 1, 77}, {1, 2, 1, 76}, {1, 3, 1, 72},
        {2, 0, .5, 76}, {2, .5, .5, 79}, {2, 1, 1, 84}, {2, 2, 1, 79}, {2, 3, 1, 76},
        {3, 0, 1.5, 74}, {3, 1.5, .5, 71}, {3, 2, 1, 67}, {3, 3, 1, 71},
    };
    static final double[][] PHRASE_2 = {
        {0, 0, .5, 81}, {0, .5, .5, 79}, {0, 1, .5, 76}, {0, 1.5, .5, 79}, {0, 2, 1, 81}, {0, 3, 1, 84},
        {1, 0, 1, 81}, {1, 1, .5, 79}, {1, 1.5, .5, 77}, {1, 2, 1, 76}, {1, 3, 1, 77},
        {2, 0, 1, 79}, {2, 1, 1, 76}, {2, 2, 1, 72}, {2, 3, 1, 76},
        {3, 0, 1, 74}, {3, 1, 1, 76}, {3, 2, 1, 79}, {3, 3, 1, 83},
    };

    static Track match() {
        Track tr = new Track(128, 16);
        for (int bar = 0; bar < 16; bar++) {
            int[] c = MATCH_CHORDS[bar % 4];
            double b0 = bar * 4;
            // driving bass: eighths, octave on the offbeats
            for (int k = 0; k < 8; k++)
                note(tr, SAW_BASS, b0 + k * 0.5, 0.42, c[0] + (k % 2 == 1 ? 12 : 0), k % 2 == 0 ? 0.34 : 0.24, 0.03);
            // 16th arpeggio over the chord
            int[] up = {1, 2, 3, 2};
            for (int k = 0; k < 16; k++)
                note(tr, ARP, b0 + k * 0.25, 0.25, c[up[k % 4]] + (k >= 8 && bar % 2 == 1 ? 12 : 0), 0.085, 0.1);
            // drums: four on the floor, backbeat, hats; a fill every 4 bars
            for (int k = 0; k < 4; k++)
                kick(tr, b0 + k, 0.62);
            snare(tr, b0 + 1, 0.30);
            snare(tr, b0 + 3, 0.30);
            for (int k = 0; k < 8; k++)
                hat(tr, b0 + k * 0.5, k % 2 == 1 ? 0.16 : 0.10, k % 2 == 1 ? 14 : 60);
            if (bar % 4 == 3) {
                snare(tr, b0 + 3.5, 0.22);
                snare(tr, b0 + 3.75, 0.26);
            }
        }
        // bars 1-4: groove only; 5-8 phrase 1; 9-12 phrase 2; 13-16 phrase 1 again
        int[] phraseStart = {4, 8, 12};
        double[][][] phrases = {PHRASE_1, PHRASE_2, PHRASE_1};
        for (int p = 0; p < 3; p++)
            for (double[] m : phrases[p])
                note(tr, SQUARE_LEAD, (phraseStart[p] + m[0]) * 4 + m[1], m[2] * 0.92, (int) m[3], 0.20, 0.12);
        return tr;
    }

    // ------------------------------------------------------------------ boss
    static final Voice STRINGS = (t, f, len) -> {
        double e = adsr(t, len, 0.006, 0.12, 0.35, 0.06);
        double s = 0;
        for (double det : new double[] {0.995, 1.0, 1.006}) {
            double p = (f * det * t) % 1.0;
            s += 2 * p - 1;
        }
        return e * s / 3;
    };

    static final Voice DARK_LEAD = (t, f, len) -> {
        double e = adsr(t, len, 0.03, 0.4, 0.75, 0.15);
        double vib = 1 + 0.006 * Math.sin(2 * Math.PI * 5 * t) * Math.min(1, t / 0.4);
        double p = (f * vib * t) % 1.0;
        double saw = 2 * p - 1;
        return e * (0.5 * saw + 0.6 * Math.sin(2 * Math.PI * f * vib * t) + 0.25 * Math.sin(4 * Math.PI * f * vib * t));
    };

    static void tom(Track tr, double beat, double gain, double pitch) {
        int s0 = tr.at(beat), n = (int) (0.45 * RATE);
        double phase = 0, lp = 0;
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            double f = pitch * (0.65 + 0.35 * Math.exp(-t * 12));
            phase += 2 * Math.PI * f / RATE;
            lp += 0.2 * (RNG.nextDouble() * 2 - 1 - lp);
            tr.add(s0 + i, gain * (Math.exp(-t * 7) * Math.sin(phase) + 0.25 * lp * Math.exp(-t * 30)));
        }
    }

    // Dm Dm Bb A | Dm Dm Gm A | Bb Bb Gm A | Dm Eb Dm A  (bass root, chord tones)
    static final int[] DM = {38, 62, 65, 69}, BB = {34, 62, 65, 70}, AM = {33, 61, 64, 69},
        GM = {43, 62, 67, 70}, EB = {39, 63, 67, 70};
    static final int[][] BOSS_CHORDS = {DM, DM, BB, AM, DM, DM, GM, AM, BB, BB, GM, AM, DM, EB, DM, AM};
    static final double[][] BOSS_MELODY = {
        {4, 0, 2, 69}, {4, 2, 1, 70}, {4, 3, 1, 69},
        {5, 0, 1.5, 65}, {5, 1.5, .5, 64}, {5, 2, 2, 62},
        {6, 0, 1, 67}, {6, 1, 1, 70}, {6, 2, 1.5, 74}, {6, 3.5, .5, 72},
        {7, 0, 2, 73}, {7, 2, 1, 76}, {7, 3, 1, 69},
        {8, 0, 1, 74}, {8, 1, 1, 77}, {8, 2, 2, 77},
        {9, 0, 1.5, 74}, {9, 1.5, .5, 70}, {9, 2, 2, 65},
        {10, 0, .5, 67}, {10, .5, .5, 70}, {10, 1, 1, 74}, {10, 2, 2, 79},
        {11, 0, 1, 76}, {11, 1, 1, 73}, {11, 2, 2, 69},
        {12, 0, 1.5, 74}, {12, 1.5, .5, 77}, {12, 2, 2, 81},
        {13, 0, 1, 79}, {13, 1, 1, 75}, {13, 2, 2, 70},
        {14, 0, 1, 69}, {14, 1, 1, 74}, {14, 2, 1, 77}, {14, 3, 1, 76},
        {15, 0, 2, 73}, {15, 2, 1, 76}, {15, 3, 1, 81},
    };

    static Track boss() {
        Track tr = new Track(140, 16);
        for (int bar = 0; bar < 16; bar++) {
            int[] c = BOSS_CHORDS[bar];
            double b0 = bar * 4;
            // relentless 16th bass, accents on the "3+3+2" pattern
            for (int k = 0; k < 16; k++) {
                boolean accent = k == 0 || k == 3 || k == 6 || k == 8 || k == 11 || k == 14;
                note(tr, SAW_BASS, b0 + k * 0.25, 0.2, c[0] + (k == 14 ? 12 : 0), accent ? 0.36 : 0.2, 0.02);
            }
            // string stabs on the accents (from bar 3 on)
            if (bar >= 2)
                for (double s : new double[] {0, 0.75, 1.5, 2.75, 3.5})
                    for (int v = 1; v <= 3; v++)
                        note(tr, STRINGS, b0 + s, 0.3, c[v] - 12, 0.11, 0.08);
            // drums: kick on 1 and 3, low toms on the syncopation, snare on 3
            kick(tr, b0, 0.62);
            kick(tr, b0 + 2, 0.5);
            tom(tr, b0 + 0.75, 0.38, 110);
            tom(tr, b0 + 1.5, 0.34, 95);
            snare(tr, b0 + 3, 0.30);
            for (int k = 0; k < 16; k++)
                hat(tr, b0 + k * 0.25, k % 4 == 2 ? 0.12 : 0.06, 70);
            // the build-up into the melody, and the turnaround of the loop
            if (bar == 3 || bar == 15)
                for (int k = 0; k < 4; k++)
                    tom(tr, b0 + 3 + k * 0.25, 0.3 + 0.05 * k, 130 - 12 * k);
        }
        for (double[] m : BOSS_MELODY)
            note(tr, DARK_LEAD, m[0] * 4 + m[1], m[2] * 0.95, (int) m[3], 0.24, 0.2);
        return tr;
    }

    // --------------------------------------------------------------- emperor
    static final Voice ORGAN = (t, f, len) -> {
        double e = adsr(t, len, 0.08, 1.0, 0.9, 0.35);
        double w = 2 * Math.PI * f * t;
        double trem = 1 + 0.04 * Math.sin(2 * Math.PI * 5.5 * t);
        return e * trem * (Math.sin(w) + 0.5 * Math.sin(2 * w) + 0.3 * Math.sin(3 * w) + 0.18 * Math.sin(4 * w) + 0.1 * Math.sin(6 * w));
    };

    static final Voice CHOIR = (t, f, len) -> {
        double e = adsr(t, len, 0.6, 2.0, 0.85, 0.8);
        double s = 0;
        double[] det = {0.996, 1.0, 1.005};
        for (int k = 0; k < det.length; k++) {
            double vib = 1 + 0.005 * Math.sin(2 * Math.PI * (4.6 + k * 0.4) * t + k);
            double ph = 2 * Math.PI * f * det[k] * vib * t;
            s += Math.sin(ph) + 0.35 * Math.sin(2 * ph) + 0.15 * Math.sin(3 * ph);
        }
        return e * s / 3;
    };

    static final Voice DRONE = (t, f, len) -> {
        double e = adsr(t, len, 0.3, 1.0, 1.0, 0.5);
        double p = (f * t) % 1.0;
        return e * (0.8 * Math.sin(2 * Math.PI * f * t) + 0.35 * (2 * p - 1) + 0.3 * Math.sin(Math.PI * f * t));
    };

    static final Voice BELL = (t, f, len) -> {
        double s = 0;
        double[][] partials = {{0.5, 0.6, 1.2}, {1.0, 1.0, 2.0}, {1.19, 0.5, 2.6}, {1.56, 0.35, 3.3}, {2.0, 0.3, 4.0}, {2.74, 0.2, 5.5}};
        for (double[] pt : partials)
            s += pt[1] * Math.sin(2 * Math.PI * f * pt[0] * t) * Math.exp(-t * pt[2] / 2.5);
        return s * Math.min(1, t / 0.003);
    };

    static void timpani(Track tr, double beat, double gain, int midi) {
        int s0 = tr.at(beat), n = (int) (1.4 * RATE);
        double f0 = hz(midi), phase = 0, lp = 0;
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            double f = f0 * (1 + 0.08 * Math.exp(-t * 20));
            phase += 2 * Math.PI * f / RATE;
            lp += 0.05 * (RNG.nextDouble() * 2 - 1 - lp);
            tr.add(s0 + i, gain * (Math.exp(-t * 2.6) * (Math.sin(phase) + 0.3 * Math.sin(2.3 * phase)) + 0.6 * lp * Math.exp(-t * 18)));
        }
    }

    static void heartbeat(Track tr, double beat, double gain) {
        for (double off : new double[] {0, 0.32}) {
            int s0 = tr.at(beat + off), n = (int) (0.35 * RATE);
            double phase = 0;
            for (int i = 0; i < n; i++) {
                double t = (double) i / RATE;
                phase += 2 * Math.PI * (38 + 30 * Math.exp(-t * 25)) / RATE;
                tr.add(s0 + i, gain * (off == 0 ? 1 : 0.7) * Math.exp(-t * 9) * Math.sin(phase));
            }
        }
    }

    // Cm Cm Db Cm | Ab Fm G G | Cm Db Ab Fm | Db Db G G  (low root, chord tones)
    static final int[] E_CM = {24, 60, 63, 67}, E_DB = {25, 61, 65, 68}, E_AB = {32, 60, 63, 68},
        E_FM = {29, 60, 65, 68}, E_G = {31, 59, 62, 67};
    static final int[][] EMPEROR_CHORDS = {E_CM, E_CM, E_DB, E_CM, E_AB, E_FM, E_G, E_G,
        E_CM, E_DB, E_AB, E_FM, E_DB, E_DB, E_G, E_G};
    static final double[][] EMPEROR_MELODY = {
        {8, 0, 2, 72}, {8, 2, 2, 75},
        {9, 0, 3, 73}, {9, 3, 1, 72},
        {10, 0, 2, 68}, {10, 2, 2, 72},
        {11, 0, 2, 68}, {11, 2, 2, 65},
        {12, 0, 2, 73}, {12, 2, 1, 72}, {12, 3, 1, 68},
        {13, 0, 4, 65},
        {14, 0, 2, 67}, {14, 2, 2, 71},
        {15, 0, 3, 74}, {15, 3, 1, 71},
    };

    /** a dark music box: a sine and its octave, fading out like a struck note */
    static final Voice MUSIC_BOX = (t, f, len) -> {
        double w = 2 * Math.PI * f * t;
        return Math.min(1, t / 0.004) * Math.exp(-t * 1.6) * (Math.sin(w) + 0.3 * Math.sin(2 * w) + 0.12 * Math.sin(5 * w) * Math.exp(-t * 6));
    };

    // first half: a slow motif on the music box (the organ plays it in the second)
    static final double[][] EMPEROR_MOTIF = {
        {0, 0, 1, 72}, {0, 1, 1, 75}, {0, 2, 2, 79},
        {1, 0, 2, 77}, {1, 2, 2, 75},
        {2, 0, 2, 77}, {2, 2, 2, 80},
        {3, 0, 4, 79},
        {4, 0, 2, 75}, {4, 2, 2, 72},
        {5, 0, 2, 77}, {5, 2, 2, 72},
        {6, 0, 2, 74}, {6, 2, 2, 71},
        {7, 0, 4, 67},
    };

    /* Kept out of the deep bass (a phone speaker turns it into a buzz): the
       drone and the timpani sit an octave or two higher than an orchestra
       would play them, with overtones, and the mix is high-passed at 70 Hz. */
    static Track emperor() {
        Track tr = new Track(66, 16);
        tr.highPass = 70;
        for (int bar = 0; bar < 16; bar++) {
            int[] c = EMPEROR_CHORDS[bar];
            double b0 = bar * 4;
            // drone on the root (65..100 Hz) and its octave, the choir on the chord
            note(tr, DRONE, b0, 4, c[0] + 12, 0.16, 0.4);
            note(tr, DRONE, b0, 4, c[0] + 24, 0.10, 0.4);
            for (int v = 1; v <= 3; v++)
                note(tr, CHOIR, b0, 4, c[v] - 12, 0.09, 0.6);
            // the organ holds the chord in the second half
            if (bar >= 8)
                for (int v = 1; v <= 3; v++)
                    note(tr, ORGAN, b0, 3.9, c[v], 0.045, 0.3);
            // timpani on the one, a softer hit before the next bar; a roll at the end
            timpani(tr, b0, 0.34, c[0] + 24);
            timpani(tr, b0 + 3.5, 0.15, c[0] + 24);
            if (bar == 7 || bar == 15)
                for (int k = 0; k < 8; k++)
                    timpani(tr, b0 + 2 + k * 0.25, 0.08 + 0.03 * k, 31 + 24);
            heartbeat(tr, b0 + 2, 0.12);
            // the bell tolls every four bars
            if (bar % 4 == 0)
                note(tr, BELL, b0, 4, 60, 0.22, 3.5);
        }
        for (double[] m : EMPEROR_MOTIF)
            note(tr, MUSIC_BOX, m[0] * 4 + m[1], m[2], (int) m[3], 0.30, 1.2);
        for (double[] m : EMPEROR_MELODY)
            note(tr, ORGAN, m[0] * 4 + m[1], m[2] * 0.97, (int) m[3] + 12, 0.20, 0.4);
        return tr;
    }

    // --------------------------------------------------------------- triumph
    /** a bright brass: saw and square partials, a quick swell, a little vibrato */
    static final Voice BRASS = (t, f, len) -> {
        double e = adsr(t, len, 0.04, 0.3, 0.8, 0.12);
        double vib = 1 + 0.004 * Math.sin(2 * Math.PI * 5.2 * t) * Math.min(1, t / 0.3);
        double w = 2 * Math.PI * f * vib * t;
        double bright = 0.6 + 0.4 * Math.min(1, t / 0.08);
        return e * (Math.sin(w) + bright * (0.55 * Math.sin(2 * w) + 0.35 * Math.sin(3 * w) + 0.2 * Math.sin(4 * w) + 0.1 * Math.sin(5 * w)));
    };

    static void cymbal(Track tr, double beat, double gain, double length) {
        int s0 = tr.at(beat), n = (int) (length * RATE);
        double prev = 0;
        for (int i = 0; i < n; i++) {
            double t = (double) i / RATE;
            double x = RNG.nextDouble() * 2 - 1;
            double hp = x - prev;
            prev = x;
            tr.add(s0 + i, gain * 0.5 * hp * Math.exp(-t * 2.2 / length) * Math.min(1, t / 0.002));
        }
    }

    // C G Am F | C F G C | Am F C G | F G C C
    static final int[] T_C = {48, 60, 64, 67}, T_G = {43, 59, 62, 67}, T_AM = {45, 60, 64, 69}, T_F = {41, 60, 65, 69};
    static final int[][] TRIUMPH_CHORDS = {T_C, T_G, T_AM, T_F, T_C, T_F, T_G, T_C, T_AM, T_F, T_C, T_G, T_F, T_G, T_C, T_C};
    static final double[][] TRIUMPH_MELODY = {
        {0, 0, .5, 67}, {0, .5, .5, 72}, {0, 1, 1, 76}, {0, 2, 2, 79},
        {1, 0, 1, 79}, {1, 1, 1, 77}, {1, 2, 1, 76}, {1, 3, 1, 74},
        {2, 0, 1.5, 76}, {2, 1.5, .5, 72}, {2, 2, 2, 69},
        {3, 0, 1, 77}, {3, 1, 1, 76}, {3, 2, 1, 74}, {3, 3, 1, 72},
        {4, 0, .5, 76}, {4, .5, .5, 79}, {4, 1, 3, 84},
        {5, 0, 1, 81}, {5, 1, 1, 79}, {5, 2, 1, 77}, {5, 3, 1, 76},
        {6, 0, 1, 74}, {6, 1, 1, 76}, {6, 2, 1, 77}, {6, 3, 1, 79},
        {7, 0, 4, 84},
        {8, 0, 1, 81}, {8, 1, 1, 84}, {8, 2, 2, 88},
        {9, 0, 1, 84}, {9, 1, 1, 81}, {9, 2, 2, 77},
        {10, 0, 1, 79}, {10, 1, 1, 84}, {10, 2, 2, 88},
        {11, 0, 2, 86}, {11, 2, 1, 83}, {11, 3, 1, 79},
        {12, 0, 1, 81}, {12, 1, 1, 77}, {12, 2, 1, 81}, {12, 3, 1, 84},
        {13, 0, 2, 86}, {13, 2, 1, 83}, {13, 3, 1, 86},
        {14, 0, 4, 88},
        {15, 0, 2, 84}, {15, 2, 1, 79}, {15, 3, 1, 76},
    };

    /** the emperor is beaten: a fanfare, kept out of the deep bass like his track */
    static Track triumph() {
        Track tr = new Track(104, 16);
        tr.highPass = 70;
        for (int bar = 0; bar < 16; bar++) {
            int[] c = TRIUMPH_CHORDS[bar];
            double b0 = bar * 4;
            // bass on the beat, the choir and strings holding the chord, brass stabs
            note(tr, ROUND_BASS, b0, 1.6, c[0], 0.30, 0.1);
            note(tr, ROUND_BASS, b0 + 2, 1.6, c[0] + 7 > 55 ? c[0] - 5 : c[0] + 7, 0.24, 0.1);
            for (int v = 1; v <= 3; v++) {
                note(tr, CHOIR, b0, 4, c[v], 0.06, 0.5);
                note(tr, STRINGS, b0 + 1.5, 0.4, c[v] - 12, 0.05, 0.1);
                note(tr, STRINGS, b0 + 3.5, 0.4, c[v] - 12, 0.05, 0.1);
            }
            // march: timpani on 1 and 3, snare on 2 and 4 with a pickup, hats
            timpani(tr, b0, 0.30, c[0] + 12);
            timpani(tr, b0 + 2, 0.22, c[0] + 19 > 67 ? c[0] + 7 : c[0] + 19);
            snare(tr, b0 + 1, 0.22);
            snare(tr, b0 + 3, 0.22);
            snare(tr, b0 + 3.75, 0.12);
            for (int k = 0; k < 8; k++)
                hat(tr, b0 + k * 0.5, 0.07, 50);
            if (bar % 8 == 0)
                cymbal(tr, b0, 0.35, 2.5);
            if (bar % 4 == 0)
                note(tr, BELL, b0, 4, 72, 0.12, 3.0);
            if (bar == 7 || bar == 15)
                for (int k = 0; k < 8; k++)
                    snare(tr, b0 + 2 + k * 0.25, 0.08 + 0.025 * k);
        }
        for (double[] m : TRIUMPH_MELODY)
            note(tr, BRASS, m[0] * 4 + m[1], m[2] * 0.94, (int) m[3], 0.17, 0.15);
        return tr;
    }

    // ------------------------------------------------------------------ output
    static void save(Track tr, Path path) throws IOException {
        float[] x = tr.buf;
        if (tr.highPass > 0) {
            // two passes of a one-pole high pass (the loop wraps: start from the end)
            double k = Math.exp(-2 * Math.PI * tr.highPass / RATE);
            for (int pass = 0; pass < 2; pass++) {
                double prevIn = x[x.length - 1], prevOut = 0;
                for (int i = 0; i < x.length; i++) {
                    double out = k * (prevOut + x[i] - prevIn);
                    prevIn = x[i];
                    prevOut = out;
                    x[i] = (float) out;
                }
            }
        }
        // gentle low pass against aliasing of the square waves
        float prev = x[x.length - 1];
        for (int i = 0; i < x.length; i++) {
            prev += 0.6f * (x[i] - prev);
            x[i] = prev;
        }
        double peak = 1e-9;
        for (float v : x)
            peak = Math.max(peak, Math.abs(v));
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        for (float v : x) {
            double s = Math.tanh(1.2 * v / peak) / Math.tanh(1.2) * 0.85;
            int q = (int) Math.round(s * 32767);
            data.write(q & 0xff);
            data.write((q >> 8) & 0xff);
        }
        byte[] pcm = data.toByteArray();
        try (DataOutputStream out = new DataOutputStream(new BufferedOutputStream(Files.newOutputStream(path)))) {
            out.writeBytes("RIFF");
            out.writeInt(Integer.reverseBytes(36 + pcm.length));
            out.writeBytes("WAVEfmt ");
            out.writeInt(Integer.reverseBytes(16));
            out.writeShort(Short.reverseBytes((short) 1));          // PCM
            out.writeShort(Short.reverseBytes((short) 1));          // mono
            out.writeInt(Integer.reverseBytes(RATE));
            out.writeInt(Integer.reverseBytes(RATE * 2));
            out.writeShort(Short.reverseBytes((short) 2));
            out.writeShort(Short.reverseBytes((short) 16));
            out.writeBytes("data");
            out.writeInt(Integer.reverseBytes(pcm.length));
            out.write(pcm);
        }
        System.out.printf("%s: %.1f s, %d KB%n", path, x.length / (double) RATE, (pcm.length + 44) / 1024);
    }

    public static void main(String[] args) throws IOException {
        Path out = Paths.get("assets", "sounds");
        save(menu(), out.resolve("music_menu.wav"));
        save(match(), out.resolve("music_match.wav"));
        save(boss(), out.resolve("music_boss.wav"));
        save(emperor(), out.resolve("music_emperor.wav"));
        save(triumph(), out.resolve("music_triumph.wav"));
    }
}
