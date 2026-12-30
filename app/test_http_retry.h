#pragma once

#include "base/base_http_retry.h"
#include "base/base_mp4.h"

static void test_http_retry(void) {
    /* MP4 trailing-moov atom detection */
    u8 mp4_tail[48] = {
        0, 0, 0, 24, 'f', 't', 'y', 'p', 'i', 's', 'o', 'm', 0, 0, 0, 0, 'i', 's', 'o', 'm', 'm', 'p', '4', '1',
        0, 0, 0, 8,  'f', 'r', 'e', 'e',
        0, 1, 0, 0,  'm', 'd', 'a', 't', 0, 0, 0, 0, 0, 0, 0, 0,
    };
    i64 moov_off = 0;
    CHECK(base_mp4_tail_moov_offset(mp4_tail, sizeof(mp4_tail), 70000, MB(4), &moov_off));
    CHECK(moov_off == 32 + 65536);
    CHECK(!base_mp4_tail_moov_offset(mp4_tail, sizeof(mp4_tail), 70000, 100, &moov_off));
    u8 mp4_fast[40] = {
        0, 0, 0, 24, 'f', 't', 'y', 'p', 'i', 's', 'o', 'm', 0, 0, 0, 0, 'i', 's', 'o', 'm', 'm', 'p', '4', '1',
        0, 0, 0, 16, 'm', 'o', 'o', 'v', 0, 0, 0, 0, 0, 0, 0, 0,
    };
    CHECK(!base_mp4_tail_moov_offset(mp4_fast, sizeof(mp4_fast), 70000, MB(4), &moov_off));
    u8 webm_hdr[16] = { 0x1A, 0x45, 0xDF, 0xA3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    CHECK(!base_mp4_tail_moov_offset(webm_hdr, sizeof(webm_hdr), 70000, MB(4), &moov_off));
    CHECK(os_http_retry_seconds(STR(" \t00120\r\n")) == 120);
    CHECK(os_http_retry_seconds_at(STR_EMPTY, 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("  "), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("0"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("+12"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("-12"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("12s"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("2147483647"), 0) == 2147483647);
    CHECK(os_http_retry_seconds_at(STR("2147483648"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("18446744073709551617"), 0) == 0);

    Str date = STR(" Sun, 06 Nov 1994 08:49:37 GMT\r\n");
    i64 target = 784111777;
    CHECK(os_http_retry_seconds_at(date, target - 60) == 60);
    CHECK(os_http_retry_seconds_at(date, target) == 0);
    CHECK(os_http_retry_seconds_at(date, target + 1) == 0);
    CHECK(os_http_retry_seconds_at(date, target - 2147483647) == 2147483647);
    CHECK(os_http_retry_seconds_at(date, target - 2147483647 - 1) == 0);
    CHECK(os_http_retry_seconds_at(date, -9223372036854775807LL - 1) == 0);
    CHECK(os_http_retry_seconds_at(STR("Thu, 01 Jan 1970 00:00:01 GMT"), 0) == 1);
    CHECK(os_http_retry_seconds_at(STR("Tue, 29 Feb 2000 00:00:00 GMT"), 951782399) == 1);
    CHECK(os_http_retry_seconds_at(STR("Sun, 29 Feb 2023 00:00:00 GMT"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("Mon, 06 Nov 1994 08:49:37 GMT"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("Sun, 06 Xxx 1994 08:49:37 GMT"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("Sun, 06 Nov 1994 24:00:00 GMT"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("Sun, 06 Nov 1994 08:49:37 UTC"), 0) == 0);
    CHECK(os_http_retry_seconds_at(STR("Sun, 06 Nov 1994 08:49 GMT"), 0) == 0);
}
