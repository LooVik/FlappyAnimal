#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

#include "profile/profile.h"

using flappy::Profile;

namespace {

// A unique path per test, cleaned up by the destructor. Tests must never leave
// files behind, or they start passing and failing depending on run order.
struct TempFile {
    std::filesystem::path path;

    explicit TempFile(const char* name)
        : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove(path);
    }
    ~TempFile() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        std::filesystem::remove(path.string() + ".tmp", ec);
    }
};

void write_file(const std::filesystem::path& path, const char* contents) {
    std::ofstream out(path, std::ios::trunc);
    out << contents;
}

}  // namespace

TEST_CASE("a saved profile loads back identically") {
    TempFile file("flappy_test_roundtrip.txt");

    Profile saved;
    saved.best_standard = 47;
    CHECK(saved.save(file.path));

    Profile loaded;
    CHECK(loaded.load(file.path));
    CHECK(loaded.best_standard == 47);
}

TEST_CASE("a missing file leaves defaults and is not a crash") {
    TempFile file("flappy_test_missing.txt");

    Profile profile;
    profile.best_standard = 99;

    CHECK_FALSE(profile.load(file.path));   // nothing to load
    CHECK(profile.best_standard == 0);      // reset to defaults, not left at 99
}

TEST_CASE("a corrupt file leaves defaults rather than garbage") {
    TempFile file("flappy_test_corrupt.txt");
    write_file(file.path, "version=1\nbest_standard=not-a-number\n");

    Profile profile;
    CHECK_FALSE(profile.load(file.path));
    CHECK(profile.best_standard == 0);
}

TEST_CASE("trailing junk after a number is rejected") {
    TempFile file("flappy_test_junk.txt");
    write_file(file.path, "version=1\nbest_standard=12abc\n");

    Profile profile;
    CHECK_FALSE(profile.load(file.path));
    CHECK(profile.best_standard == 0);
}

TEST_CASE("a save from a NEWER schema version is ignored") {
    TempFile file("flappy_test_version.txt");
    write_file(file.path, "version=99\nbest_standard=1234\n");

    Profile profile;
    CHECK_FALSE(profile.load(file.path));
    CHECK(profile.best_standard == 0);   // NOT 1234
}

TEST_CASE("a version 1 profile still loads, keeping its score") {
    // The migration case, and the reason the version check is a range rather
    // than an equality. Before skins existed this was the whole file format.
    // A player upgrading must not lose their best score.
    TempFile file("flappy_test_v1.txt");
    write_file(file.path, "version=1\nbest_standard=42\n");

    Profile profile;
    CHECK(profile.load(file.path));
    CHECK(profile.best_standard == 42);
    CHECK(profile.selected_skin == 0);   // absent field keeps its default
}

TEST_CASE("a version 1 profile is rewritten as the current version") {
    TempFile file("flappy_test_upgrade.txt");
    write_file(file.path, "version=1\nbest_standard=17\n");

    Profile profile;
    CHECK(profile.load(file.path));
    profile.selected_skin = 4;
    CHECK(profile.save(file.path));

    Profile reloaded;
    CHECK(reloaded.load(file.path));
    CHECK(reloaded.best_standard == 17);   // carried through the upgrade
    CHECK(reloaded.selected_skin == 4);
}

TEST_CASE("version zero and negative versions are rejected") {
    TempFile file("flappy_test_v0.txt");
    write_file(file.path, "version=0\nbest_standard=9\n");

    Profile profile;
    CHECK_FALSE(profile.load(file.path));
    CHECK(profile.best_standard == 0);
}

TEST_CASE("the selected skin survives a round trip") {
    TempFile file("flappy_test_skin.txt");

    Profile saved;
    saved.best_standard = 60;
    saved.selected_skin = 9;
    CHECK(saved.save(file.path));

    Profile loaded;
    CHECK(loaded.load(file.path));
    CHECK(loaded.selected_skin == 9);
}

TEST_CASE("a version 2 profile still loads, and sound defaults to on") {
    // The second migration. v2 knew about skins but not about sound, so the
    // score AND the chosen skin must survive while sound_on takes its default.
    TempFile file("flappy_test_v2.txt");
    write_file(file.path, "version=2\nbest_standard=88\nselected_skin=5\n");

    Profile profile;
    CHECK(profile.load(file.path));
    CHECK(profile.best_standard == 88);
    CHECK(profile.selected_skin == 5);
    CHECK(profile.sound_on);            // absent field keeps its default
}

TEST_CASE("sound off survives a round trip") {
    TempFile file("flappy_test_sound.txt");

    Profile saved;
    saved.sound_on = false;
    CHECK(saved.save(file.path));

    Profile loaded;
    CHECK(loaded.load(file.path));
    CHECK_FALSE(loaded.sound_on);
}

TEST_CASE("any non-zero sound flag means on") {
    TempFile file("flappy_test_soundflag.txt");
    write_file(file.path, "version=3\nbest_standard=1\nsound_on=7\n");

    Profile profile;
    CHECK(profile.load(file.path));
    CHECK(profile.sound_on);
}

TEST_CASE("a non-numeric sound flag is rejected as corrupt") {
    TempFile file("flappy_test_soundbad.txt");
    write_file(file.path, "version=3\nbest_standard=1\nsound_on=yes\n");

    Profile profile;
    CHECK_FALSE(profile.load(file.path));
}

TEST_CASE("a negative skin index is rejected as corrupt") {
    TempFile file("flappy_test_negskin.txt");
    write_file(file.path, "version=2\nbest_standard=5\nselected_skin=-3\n");

    Profile profile;
    CHECK_FALSE(profile.load(file.path));
    CHECK(profile.selected_skin == 0);
}

TEST_CASE("unknown keys are skipped, known ones still load") {
    TempFile file("flappy_test_unknown.txt");
    write_file(file.path, "version=1\nfeathers=500\nbest_standard=8\n");

    Profile profile;
    CHECK(profile.load(file.path));
    CHECK(profile.best_standard == 8);
}

TEST_CASE("saving leaves no temporary file behind") {
    TempFile file("flappy_test_tmp.txt");

    Profile profile;
    profile.best_standard = 3;
    CHECK(profile.save(file.path));

    CHECK(std::filesystem::exists(file.path));
    CHECK_FALSE(std::filesystem::exists(file.path.string() + ".tmp"));
}

TEST_CASE("saving twice overwrites cleanly") {
    TempFile file("flappy_test_overwrite.txt");

    Profile first;
    first.best_standard = 5;
    CHECK(first.save(file.path));

    Profile second;
    second.best_standard = 11;
    CHECK(second.save(file.path));

    Profile loaded;
    CHECK(loaded.load(file.path));
    CHECK(loaded.best_standard == 11);
}