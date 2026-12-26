// cf_hud_test.cpp - paints the weapon slots as in the game (cf_hud.cpp) at every picture size, both looks, all three kinds of controller: they fit, nothing is
// cut off, long names too. With a file name it writes one picture (BMP) to look at.
#include "../cf_hud.cpp"
#include <vector>
static int bad, n;
#define CHECK(c) do { ++n; if (!(c)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(int argc, char** argv) {
    static uint32_t px[1600 * 800];
    std::vector<uint32_t> sheet(1200 * 700, 0xFF507060u); int sy = 10;
    for (int H : {720, 800, 1080, 1440, 2160}) for (int look = 0; look < 2; ++look) for (int direct = 0; direct < 2; ++direct) for (int longName = 0; longName < 2; ++longName) {
        EwHudInput in; memset(&in, 0, sizeof in);
        in.valid = 1; in.activePos = 1; in.directMode = direct; in.hasThird = 1; in.hudStyle = look;
        snprintf(in.names[0], sizeof in.names[0], "Bizen Uchigatana");
        snprintf(in.names[1], sizeof in.names[1], "%s", longName ? "Ichimonji Norimune of the Eastern Expedition X" : "Monohoshizao");
        snprintf(in.names[2], sizeof in.names[2], "Tonbokiri");
        EwHudModel m; EwHudBuild(&in, &m);
        for (int pad = 0; pad < 3; ++pad) {
            int w = 0, h = 0;
            CHECK(CfHudPaintTest(px, 1600 * 800, &m, H, pad, &w, &h));
            CHECK(w > 60 && h > 40 && w < H * 16 / 9 / 2 && h < H / 4);
            int edge = 0, lit = 0;  // the column next to the right border is only the box: no text runs into it
            for (int y = h / 4; y < h * 3 / 4; ++y) edge += (px[y * w + w - 4] & 0xFF) > 0x60;
            for (int i = 0; i < w * h; ++i) lit += (px[i] & 0xFF00) > 0xB000;
            if (!(look && m.activeRow > 0)) CHECK(edge == 0);
            CHECK(lit > 100);
            if (H == 1080 && !longName && pad < 2 && sy + h < 690) {
                for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { uint32_t& d = sheet[(sy + y) * 1200 + 20 + pad * 500 + x]; const uint32_t s = px[y * w + x], a = 255 - (s >> 24); uint32_t o = 0xFF000000u; for (int c = 0; c < 24; c += 8) o |= ((s >> c & 255) + (d >> c & 255) * a / 255) << c; d = o; }
                if (pad) sy += h + 14;
            }
        }
    }
    if (argc > 1) if (FILE* f = fopen(argv[1], "wb")) {
        BITMAPFILEHEADER b = {0x4D42, (DWORD)(54 + sheet.size() * 4), 0, 0, 54}; BITMAPINFOHEADER i = {40, 1200, -700, 1, 32, 0, 0, 0, 0, 0, 0};
        fwrite(&b, 14, 1, f); fwrite(&i, 40, 1, f); fwrite(sheet.data(), 4, sheet.size(), f); fclose(f);
    }
    printf("cf_hud_test: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
