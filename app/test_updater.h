#pragma once

/*
 * app/test_updater.h — Unit & Headless UI Tests for Updater Manifest [changelog] & Popover.
 */

static void test_updater_changelog(void) {
    Str mf = STR(
        "version = 0.2.0\r\n"
        "notes = ChanDesk v0.2.0\r\n"
        "linux_url = chandesk-linux-x64\r\n"
        "linux_size = 420000\r\n"
        "win_url = chandesk-win64.exe\r\n"
        "win_size = 860000\r\n"
        "\r\n"
        "[changelog]\r\n"
        "## v0.2.0 (2026-12-30)\r\n"
        "- Added changelog notes to the updater.\r\n"
        "- Fixed a minor scroll jump in threads.\r\n"
        "\r\n"
        "## v0.1.6 (2026-12-29)\r\n"
        "- Added post and file counts to the top bar.\r\n"
    );
    UpdateManifest *um = (UpdateManifest *)os_mem_calloc(1, sizeof(UpdateManifest));
    CHECK(um != 0);
    CHECK(upd_manifest_parse(mf, um));
    CHECK(str_eq(str_from_cstr(um->version), STR("0.2.0")));
    CHECK(um->linux_size == 420000 && um->win_size == 860000);
    CHECK(str_contains_nocase(str_from_cstr(um->changelog), STR("## v0.2.0")));
    CHECK(str_contains_nocase(str_from_cstr(um->changelog), STR("Added changelog notes")));
    CHECK(str_contains_nocase(str_from_cstr(um->changelog), STR("## v0.1.6")));

    char pv[UPD_VER_CAP] = {0};
    Str pl = STR_EMPTY;
    CHECK(upd_changelog_parse_header(STR("## v0.2.0 (2026-12-30)"), pv, &pl));
    CHECK(str_eq(str_from_cstr(pv), STR("0.2.0")));
    CHECK(str_eq(pl, STR("v0.2.0 (2026-12-30)")));
    CHECK(upd_changelog_parse_header(STR("## [0.1.6] - 2026-12-29"), pv, &pl));
    CHECK(str_eq(str_from_cstr(pv), STR("0.1.6")));
    CHECK(!upd_changelog_parse_header(STR("- Added changelog notes"), pv, &pl));
    CHECK(!upd_changelog_parse_header(STR("# Changelog"), pv, &pl));

    AppState *uapp = (AppState *)os_mem_calloc(1, sizeof(AppState));
    CHECK(uapp != 0);
    app_init(uapp);
    uapp->popover = POP_UPDATER;
    uapp->updater.stage = UPD_STAGE_AVAILABLE;
    cstr_copy_cstr(uapp->updater.available_version, (isize)sizeof(uapp->updater.available_version), "0.2.0");
    uapp->updater.expected_size = 860000;
    StrBuf clsb = { (u8 *)uapp->updater.changelog, UPD_CHANGELOG_CAP, 0 };
    sb_fmt(&clsb, "%s", um->changelog);
    for (i32 rep = 0; rep < 12; ++rep) {
        sb_fmt(&clsb, "\n- Extra changelog item %d with enough words to wrap cleanly across lines.", rep);
    }
    os_mem_free(um);

    const i32 UW = 960, UH = 640;
    u32 *ufb = (u32 *)os_mem_calloc((usize)UW * (usize)UH, sizeof(u32));
    SwCanvas ucv = {0};
    canvas_init(&ucv, ufb, UW, UH);
    OS_Input uinp = {0};
    uinp.win_w = UW;
    uinp.win_h = UH;
    uinp.focused = 1;
    uinp.visible = 1;
    uinp.mouse_in_window = 1;
    uinp.mouse_x = UW - 120;
    uinp.mouse_y = UH - 160;
    app_update_and_render(uapp, &uinp, &ucv, 1.0);
    CHECK(!uapp->updater_source_open);
    uinp.scroll_y = 2.0f;
    app_update_and_render(uapp, &uinp, &ucv, 1.016);
    CHECK(uapp->updater_pop_scroll.target_y > 0.0f);

    os_mem_free(ufb);
    app_shutdown(uapp);
    os_mem_free(uapp);
}
