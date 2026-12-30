// Plays videos from a simulated microSD card on a computer, and checks every pixel of
// videos that were made for the test. Includes the source files it needs.

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

// The test looks at the inside of the screens
#define private public
#define protected public
#include "engine/assets.cpp"
#include "engine/cardsave.cpp"
#include "engine/font.cpp"
#include "engine/framebuffer.cpp"
#include "engine/gamesave.cpp"
#undef HEADER_MAGIC
#include "engine/image.cpp"
#include "engine/romstore.cpp"
#include "engine/sound.cpp"
#include "engine/text.cpp"
#include "engine/theme.cpp"
#include "../src/engine/video.cpp"
#include "screens/romlistscreen.cpp"
#include "../src/screens/videofiles.cpp"
#include "../src/screens/videoscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#include "gameflash.h"
#include "simcard.h"
#include "testsettings.h"
#include "../src/registry.cpp"
#include "../src/icons.cpp"

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }
static uint32_t testTime;
uint32_t time_us_32() { return testTime; }

#define CARD_SECTORS (64 * 2048)

static Display display;
static int exits;
static std::string folder;

static void onReturn(int8_t, uint8_t option) {
    CHECK(option == 1);
    exits++;
}

static void writeFile(const char *path, const std::vector<uint8_t> &data) {
    FIL file;
    UINT size;
    CHECK(f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    CHECK(f_write(&file, data.data(), data.size(), &size) == FR_OK && size == data.size());
    CHECK(f_close(&file) == FR_OK);
}

static void formatCard(uint32_t sectors = CARD_SECTORS) {
    static uint8_t work[4096];
    MKFS_PARM format = {FM_FAT | FM_FAT32, 0, 0, 0, 0};
    card.insert(CARD_LARGE, sectors);
    CHECK(openStorage() == STORAGE_UNKNOWN_FORMAT);
    CHECK(f_mkfs("", &format, work, sizeof(work)) == FR_OK && openStorage() == STORAGE_READY);
}

static void show(RomListScreen &screen, const char *name) {
    screen.draw(&display);
    if(!folder.empty())
        display.save((folder + "/romlist-" + name + ".ppm").c_str());
}

static bool shows(RomListScreen &screen, const char *message) {
    screen.draw(&display);
    return screen.state == RomListScreen::MESSAGE && strcmp(screen.message, message) == 0;
}

static void press(RomListScreen &screen, uint8_t key) {
    screen.keyPressed(key);
    screen.keyReleased(key);
    screen.draw(&display);
}

static void select(RomListScreen &screen, const char *title) {
    CHECK(screen.state == RomListScreen::LIST);
    for (int i = 0; i < screen.count; i++)
        if(strcmp(screen.entries[i].title, title) == 0) {
            screen.selected = i;
            return;
        }
    CHECK(!"title is in the list");
}



// Each block mode, against colors that were calculated by hand
static void testVideoBlocks() {
    std::vector<Color> pixels(4 * DISPLAY_WIDTH, Color((uint16_t)0x1234));
    std::vector<uint16_t> data = {1 << 2 | 2 << 4 | 3 << 14, 0xabcd,
        0x0000, 0xffff, 0x8001,
        0x0000, 0xffff, 0x00e4, 0xc000};
    data.resize(data.size() + 9);
    CHECK(drawVideoRow(data.data(), pixels.data()) == data.data() + data.size());
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            uint16_t expected = 0x1234;
            if(x >= 4 && x < 8)
                expected = 0xabcd;
            else if(x >= 8 && x < 12)
                expected = (x == 8 && y == 0) || (x == 11 && y == 3) ? 0xffff : 0;
            else if(x >= 28 && x < 32) {
                // The first row has all four, and the last pixel is the fourth one
                const uint16_t colors[] = {0, 0xffff, (uint16_t)(10 | 21 << 5 | 10 << 11), (uint16_t)(20 | 41 << 5 | 20 << 11)};
                expected = y == 0 ? colors[x - 28] : x == 31 && y == 3 ? colors[3] : 0;
            }
            CHECK(pixels[y * DISPLAY_WIDTH + x].value == expected);
        }
}

#define VIDEO_KEYS 60
#define VIDEO_PICTURE_US 33484

// Each key picture has one color, and each picture after it changes one more block. So a
// wrong picture before it is always visible.
static std::vector<uint8_t> makeVideo(int pictures) {
    std::vector<uint8_t> file(VIDEO_HEADER_SIZE);
    VideoHeader header = {VIDEO_MAGIC, VIDEO_VERSION, 320, 240, SAMPLE_RATE, 900, VIDEO_KEYS, VIDEO_PICTURE_US, (uint32_t)pictures, 0, 0};
    std::vector<uint32_t> index;
    auto add = [&](const void *data, size_t size) { file.insert(file.end(), (const uint8_t*)data, (const uint8_t*)data + size); };
    int samples = 0;
    for (int i = 0; i < pictures; i++) {
        const int block = 4799 - i % VIDEO_KEYS * 3;
        std::vector<uint16_t> words;
        for (int j = 0; j < 4800; j++) {
            const bool isKey = i % VIDEO_KEYS == 0;
            if(j % 8 == 0)
                words.push_back(isKey ? 0x5555 : j / 8 == block / 8 ? 1 << block % 8 * 2 : 0);
            if(isKey || j == block)
                words.push_back(1000 + i);
        }
        if(words.size() % 2 == 1)
            words.push_back(0);
        std::vector<int16_t> sound((i + 1) * 725 - i / 6 - samples, 1000);
        if(sound.size() % 2 == 1)
            sound.push_back(1000);
        samples += sound.size();
        VideoPacket packet = {(uint32_t)(sizeof(VideoPacket) + sound.size() * 2 + words.size() * 2), (uint16_t)sound.size(), i % VIDEO_KEYS == 0};
        if(packet.isKey)
            index.push_back(file.size());
        header.largestPacket = std::max(header.largestPacket, packet.size);
        add(&packet, sizeof(packet));
        add(sound.data(), sound.size() * 2);
        add(words.data(), words.size() * 2);
    }
    header.indexStart = file.size();
    add(index.data(), index.size() * 4);
    memcpy(file.data(), &header, sizeof(header));
    return file;
}

static bool showsPicture(int number, int rows = DISPLAY_HEIGHT) {
    const int first = number / VIDEO_KEYS * VIDEO_KEYS;
    for (int y = 0; y < rows; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            const int distance = 4799 - (y / 4 * 80 + x / 4);
            const bool isChanged = distance > 0 && distance % 3 == 0 && distance / 3 <= number - first;
            if(display.getPixel(x, y).value != 1000 + first + (isChanged ? distance / 3 : 0))
                return false;
        }
    return true;
}

static VideoScreen *video(RomListScreen &screen) {
    return static_cast<VideoScreen*>(screen.game);
}

// One frame of the console, which also plays the sound for this long
static void runVideoFrame(RomListScreen &screen, int microseconds = 16742) {
    static int64_t left = 0;
    int16_t samples[128];
    testTime += microseconds;
    for (left += (int64_t)microseconds * 21647; left >= 128 * 1000000ll; left -= 128 * 1000000ll)
        mixSound(samples, 128);
    screen.update(17);
    screen.draw(&display);
}

static void testVideos() {
    testVideoBlocks();
    formatCard();
    exits = 0;
    {
        RomListScreen empty(videoFiles, onReturn, NULL, 0, 1);
        CHECK(shows(empty, "No videos in the folder videos"));
    }
    CHECK(f_mkdir("/videos") == FR_OK);
    const std::vector<uint8_t> good = makeVideo(610);
    std::vector<uint8_t> file = good;
    writeFile("/videos/Good.gtv", good);
    file[4] = 2;
    writeFile("/videos/Newer.gtv", file);
    writeFile("/videos/Short.gtv", std::vector<uint8_t>(good.begin(), good.end() - 1));
    writeFile("/videos/Text.gtv", std::vector<uint8_t>(600, 'a'));
    const int erases = romErases;
    testTime = 0xffffffff - 3000000; // The clock starts again at 0 after three seconds

    RomListScreen screen(videoFiles, onReturn, NULL, 0, 1);
    CHECK(screen.count == 4 && !screen.isFullScreen());
    const char *problems[][2] = {{"Newer", "This video needs a newer version of Media"}, {"Short", "The file is incomplete"}, {"Text", "This is not a GameTiger video"}};
    for (auto &problem : problems) {
        select(screen, problem[0]);
        press(screen, KEY_A);
        CHECK(shows(screen, problem[1]));
        press(screen, KEY_B);
    }

    // Two frames for each picture, and the sound stays at its distance
    select(screen, "Good");
    press(screen, KEY_A);
    CHECK(screen.state == RomListScreen::PLAYING && screen.isFullScreen() && screen.entries == NULL);
    int frames = 0;
    for (; video(screen)->nextPicture == 0; frames++)
        runVideoFrame(screen);
    CHECK(frames < 6 && showsPicture(0));
    for (int i = 1; i < 400; i++) {
        runVideoFrame(screen);
        CHECK((int)video(screen)->nextPicture == i);
        runVideoFrame(screen);
        CHECK((int)video(screen)->nextPicture == i + 1);
        CHECK(stream->isPlaying && abs((int)stream->getLevel() - 900 - 725) < 300);
        if(i % 50 == 7)
            CHECK(showsPicture(i));
    }

    // The bar goes away again, and nothing is lost
    press(screen, KEY_A);
    CHECK(stream == NULL && showsPicture(399, BAR_TOP) && !showsPicture(399));
    show(screen, "video-pause");
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->nextPicture == 400);
    press(screen, KEY_A);
    CHECK(showsPicture(399));
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->nextPicture > 405 && showsPicture(video(screen)->nextPicture - 1));

    // Ten seconds are about 298 pictures. Goes to the key picture before that.
    press(screen, KEY_LEFT);
    CHECK(video(screen)->nextPicture == 60);
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->nextPicture > 65 && showsPicture(video(screen)->nextPicture - 1));
    // Also while paused, and before the start and behind the end
    press(screen, KEY_START);
    const std::pair<uint8_t, int> steps[] = {{KEY_LEFT, 0}, {KEY_RIGHT, 240}, {KEY_RIGHT, 480}, {KEY_RIGHT, 600}, {KEY_RIGHT, 600}, {KEY_LEFT, 300}};
    for (auto &step : steps) {
        press(screen, step.first);
        for (int i = 0; i < 10; i++)
            runVideoFrame(screen);
        CHECK(video(screen)->state == VideoScreen::PAUSED && (int)video(screen)->nextPicture == step.second + 1 && showsPicture(step.second, BAR_TOP));
    }
    // Two at once, and keys while it reads
    press(screen, KEY_RIGHT);
    press(screen, KEY_LEFT);
    press(screen, KEY_A);
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->state == VideoScreen::PLAYING && showsPicture(video(screen)->nextPicture - 1));

    // Slow frames: it catches up, and does not lose the sound
    for (int i = 0; i < 60; i++)
        runVideoFrame(screen, i % 10 == 0 ? 60000 : 16742);
    // A long pause of the card
    runVideoFrame(screen, 1500000);
    for (int i = 0; i < 60; i++)
        runVideoFrame(screen);
    CHECK(stream->isPlaying && abs((int)stream->getLevel() - 900 - 362) < 800 && showsPicture(video(screen)->nextPicture - 1));

    // Goes back to the list at the end
    press(screen, KEY_RIGHT);
    for (int i = 0; i < 2000 && screen.state == RomListScreen::PLAYING; i++)
        runVideoFrame(screen);
    CHECK(screen.state == RomListScreen::LIST && stream == NULL && !screen.isFullScreen());

    // Without the card
    select(screen, "Good");
    press(screen, KEY_A);
    for (int i = 0; i < 30; i++)
        runVideoFrame(screen);
    card.type = CARD_NONE;
    for (int i = 0; i < 300; i++)
        runVideoFrame(screen);
    CHECK(strcmp(video(screen)->errorText, "Cannot read the SD card") == 0 && !screen.isFullScreen() && stream == NULL);
    press(screen, KEY_A);
    press(screen, KEY_LEFT);
    card.type = CARD_LARGE;
    press(screen, KEY_B);
    runVideoFrame(screen);
    CHECK(screen.state == RomListScreen::LIST);

    // Damaged files never write or read outside of their memory
    srand(1);
    for (int i = 0; i < 30; i++) {
        file = good;
        for (int j = 0; j < 200; j++)
            file[VIDEO_HEADER_SIZE + rand() % (file.size() - VIDEO_HEADER_SIZE) / (i % 3 * 30 + 1)] = rand();
        if(i == 0) // A packet without a size
            memset(&file[VIDEO_HEADER_SIZE], 0, 4);
        writeFile("/videos/Damaged.gtv", file);
        RomListScreen damaged(videoFiles, onReturn, NULL, 0, 1);
        select(damaged, "Damaged");
        press(damaged, KEY_A);
        for (int j = 0; j < 80 && damaged.state == RomListScreen::PLAYING; j++) {
            runVideoFrame(damaged);
            if(j % 20 == 19)
                press(damaged, KEY_RIGHT);
        }
        CHECK(i > 0 || strcmp(video(damaged)->errorText, "This video is damaged") == 0);
        if(i == 0)
            show(damaged, "video-damaged");
    }
    CHECK(exits == 0 && romErases == erases);
}

// Usage: video_test [folder for screenshots]
int main(int argc, char **argv) {
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    folder = argc > 1 ? argv[1] : "";
    testVideoBlocks();
    testVideos();
    fprintf(stderr, "Videos passed\n");
    return 0;
}
