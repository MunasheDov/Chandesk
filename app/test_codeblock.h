#pragma once

/*
 * Code Block, Heuristic Language Detection, Power-of-Ten Tokenizer Fuzzing,
 * Syntax Rendering, Selection & Copy Integration Tests.
 */

#include "app/chan_codeblock.h"

static void test_check_spans_valid(const SynSpan *spans, i32 n, i32 max_spans, i32 len) {
    CHECK(n >= 0 && n <= max_spans);
    i32 prev_end = 0;
    for (i32 i = 0; i < n; ++i) {
        CHECK(spans[i].start >= prev_end);
        CHECK(spans[i].end > spans[i].start);
        CHECK(spans[i].end <= len);
        CHECK(spans[i].kind > SYN_PLAIN && spans[i].kind < SYN_KIND_COUNT);
        prev_end = spans[i].end;
    }
}

static b32 test_has_span_kind(Str src, const SynSpan *spans, i32 n, Str needle, SynTokKind want) {
    for (i32 i = 0; i < n; ++i) {
        if (spans[i].kind != want) continue;
        Str tok = str_slice(src, spans[i].start, spans[i].end);
        if (str_eq(tok, needle)) return 1;
    }
    return 0;
}

static void test_syntax_lang_detection_and_tokens(void) {
    CHECK(syn_verify_tables_sorted());

    /* Heuristic language detection across /g/ languages */
    CHECK(syn_detect_lang(STR("#include <stdio.h>\nint main(void) {\n    printf(\"hi\\n\");\n    return 0;\n}")) == SYN_LANG_C);
    CHECK(syn_detect_lang(STR("char const *msg // pointer of const char\nchar *const msg // const pointer of char\n\nconst char *msg // const pointer of char - wut??? pls no use me thx")) == SYN_LANG_C);
    CHECK(syn_detect_lang(STR("#include <iostream>\nint main() {\n    std::vector<int> v;\n    std::cout << v.size();\n}")) == SYN_LANG_CPP);
    CHECK(syn_detect_lang(STR("def fib(n):\n    if n <= 1:\n        return n\n    return fib(n-1) + fib(n-2)\nprint(fib(10))")) == SYN_LANG_PYTHON);
    CHECK(syn_detect_lang(STR("fn main() {\n    let mut xs: Vec<i32> = Vec::new();\n    println!(\"{:?}\", xs);\n}")) == SYN_LANG_RUST);
    CHECK(syn_detect_lang(STR("const greet = (name) => {\n    if (name === undefined) return;\n    console.log(`hi ${name}`);\n};")) == SYN_LANG_JS);
    CHECK(syn_detect_lang(STR("#!/bin/bash\nset -e\necho \"hello $USER\"\n")) == SYN_LANG_SHELL);
    CHECK(syn_detect_lang(STR("sudo chmod +x run.sh\ngrep -rn foo . | awk '{print $1}'")) == SYN_LANG_SHELL);
    CHECK(syn_detect_lang(STR("package main\nimport \"fmt\"\nfunc main() {\n    x := 42\n    fmt.Println(x)\n}")) == SYN_LANG_GO);
    CHECK(syn_detect_lang(STR("import java.util.*;\npublic class Main {\n    public static void main(String[] a) { System.out.println(1); }\n}")) == SYN_LANG_JAVA);
    CHECK(syn_detect_lang(STR("using System;\nclass P { static void Main() { Console.WriteLine(1); } }")) == SYN_LANG_CSHARP);
    CHECK(syn_detect_lang(STR("SELECT id, name FROM users WHERE active = 1 ORDER BY id DESC;")) == SYN_LANG_SQL);
    CHECK(syn_detect_lang(STR("<!DOCTYPE html>\n<html><body><div class=\"x\">hi</div></body></html>")) == SYN_LANG_HTML);
    CHECK(syn_detect_lang(STR("@media (max-width: 600px) { .box { display: flex; padding: 8px; color: #ff00aa; } }")) == SYN_LANG_CSS);
    CHECK(syn_detect_lang(STR("{\"board\": \"g\", \"threads\": [1, 2, 3], \"ok\": true}")) == SYN_LANG_JSON);
    CHECK(syn_detect_lang(STR("section .text\nmov rax, 60\nxor rdi, rdi\nsyscall")) == SYN_LANG_ASM);
    CHECK(syn_detect_lang(STR("local function f(t)\n    for i, v in ipairs(t) do\n        if v ~= nil then print(v) end\n    end\nend")) == SYN_LANG_LUA);
    CHECK(syn_detect_lang(STR("const std = @import(\"std\");\npub fn add(comptime T: type, a: T) T { return a; }")) == SYN_LANG_ZIG);
    CHECK(syn_detect_lang(STR("module Main where\ndata Tree a = Leaf a deriving (Show)\nmain = putStrLn \"hi\"")) == SYN_LANG_HASKELL);
    CHECK(syn_detect_lang(STR("(defun fact (n) (if (<= n 1) 1 (* n (fact (- n 1)))))")) == SYN_LANG_LISP);
    CHECK(syn_detect_lang(STR("diff --git a/foo.c b/foo.c\n--- a/foo.c\n+++ b/foo.c\n@@ -1,2 +1,2 @@\n-old\n+new")) == SYN_LANG_DIFF);
    CHECK(syn_detect_lang(STR("[settings]\ntheme = tomorrow\nzoom = 1.25\n")) == SYN_LANG_INI);

    /* Plain prose / ASCII art should fall back to SYN_LANG_PLAIN */
    CHECK(syn_detect_lang(STR("hello world this is just a regular note\nwith two lines")) == SYN_LANG_PLAIN);
    CHECK(syn_detect_lang(STR("+-------+\n|  box  |\n+-------+")) == SYN_LANG_PLAIN);

    /* Detailed token verification: C */
    {
        Str code = STR("#include <stdio.h>\n/* multi\nline */\nint main(void) { printf(\"hi\"); return 0x2A; }");
        SynSpan spans[64];
        i32 n = syn_tokenize(code, SYN_LANG_C, spans, 64);
        test_check_spans_valid(spans, n, 64, (i32)code.len);
        CHECK(test_has_span_kind(code, spans, n, STR("#include"), SYN_PREPROC));
        CHECK(test_has_span_kind(code, spans, n, STR("<stdio.h>"), SYN_STRING));
        CHECK(test_has_span_kind(code, spans, n, STR("/* multi\nline */"), SYN_COMMENT));
        CHECK(test_has_span_kind(code, spans, n, STR("int"), SYN_TYPE));
        CHECK(test_has_span_kind(code, spans, n, STR("main"), SYN_FUNC));
        CHECK(test_has_span_kind(code, spans, n, STR("\"hi\""), SYN_STRING));
        CHECK(test_has_span_kind(code, spans, n, STR("return"), SYN_KEYWORD));
        CHECK(test_has_span_kind(code, spans, n, STR("0x2A"), SYN_NUMBER));
    }

    /* Rust lifetimes must NOT eat subsequent code as an unterminated char literal */
    {
        Str code = STR("#[derive(Debug)]\nfn pick<'a>(s: &'a str, c: char) -> &'a str { let q = '\\n'; println!(\"{}\", q); s }");
        SynSpan spans[64];
        i32 n = syn_tokenize(code, SYN_LANG_RUST, spans, 64);
        test_check_spans_valid(spans, n, 64, (i32)code.len);
        CHECK(test_has_span_kind(code, spans, n, STR("#[derive(Debug)]"), SYN_PREPROC));
        CHECK(test_has_span_kind(code, spans, n, STR("'a"), SYN_PREPROC));
        CHECK(test_has_span_kind(code, spans, n, STR("'\\n'"), SYN_STRING));
        CHECK(test_has_span_kind(code, spans, n, STR("println"), SYN_FUNC));
        CHECK(test_has_span_kind(code, spans, n, STR("str"), SYN_TYPE));
    }

    /* JSON keys vs values & Diff lines */
    {
        Str j = STR("{\"key\": \"val\", \"n\": 123, \"ok\": true}");
        SynSpan spans[32];
        i32 n = syn_tokenize(j, SYN_LANG_JSON, spans, 32);
        test_check_spans_valid(spans, n, 32, (i32)j.len);
        CHECK(test_has_span_kind(j, spans, n, STR("\"key\""), SYN_FUNC));
        CHECK(test_has_span_kind(j, spans, n, STR("\"val\""), SYN_STRING));
        CHECK(test_has_span_kind(j, spans, n, STR("123"), SYN_NUMBER));
        CHECK(test_has_span_kind(j, spans, n, STR("true"), SYN_KEYWORD));
    }
}

static void test_syntax_power_of_ten_adversarial(void) {
    SynSpan spans[64];
    /* Null / empty / invalid lang / tiny cap */
    CHECK(syn_tokenize(STR_EMPTY, SYN_LANG_C, spans, 64) == 0);
    CHECK(syn_tokenize(STR("int x = 1;"), SYN_LANG_C, 0, 64) == 0);
    CHECK(syn_tokenize(STR("int x = 1;"), SYN_LANG_C, spans, 0) == 0);
    CHECK(syn_tokenize(STR("int x = 1;"), (SynLang)99, spans, 64) == 0);
    CHECK(syn_tokenize(STR("int x = 1;"), SYN_LANG_PLAIN, spans, 64) == 0);
    CHECK(syn_detect_lang(STR_EMPTY) == SYN_LANG_PLAIN);

    /* Embedded NUL bytes, trailing escapes, unterminated comments/strings, invalid UTF-8 */
    static const u8 kNasty[] = {
        '"', 'a', '\\', 0x00, 'b', '"', ' ', '/', '*', 0xFF, 0xFE, 0x80, '\0', '\\',
    };
    Str nasty = str_make(kNasty, (isize)sizeof(kNasty));
    (void)syn_detect_lang(nasty);
    for (SynLang li = 0; li < SYN_LANG_COUNT; ++li) {
        i32 n = syn_tokenize(nasty, li, spans, 64);
        test_check_spans_valid(spans, n, 64, (i32)nasty.len);
    }

    static const char *const kEdgeCases[] = {
        "\"unterminated\\",
        "'unterminated\\",
        "\"\"\"triple unterminated\\",
        "/* unterminated block",
        "--[[ unterminated lua",
        "{- unterminated hs",
        "<!-- unterminated html",
        "a'b'c'd'e'\\",
        "########################################",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
        "$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$$",
        "0x",
        "1e+",
        "<<<>>><<>><",
    };
    for (isize ei = 0; ei < (isize)countof(kEdgeCases); ++ei) {
        Str s = str_from_cstr(kEdgeCases[ei]);
        (void)syn_detect_lang(s);
        for (SynLang li = 0; li < SYN_LANG_COUNT; ++li) {
            i32 n = syn_tokenize(s, li, spans, 4);
            test_check_spans_valid(spans, n, 4, (i32)s.len);
        }
    }

    /* Oversized input (> SYN_MAX_INPUT_BYTES) must clamp cleanly without OOB or hang */
    isize big_len = SYN_MAX_INPUT_BYTES + 4096;
    u8 *big = (u8 *)os_mem_alloc((usize)big_len);
    for (isize i = 0; i < big_len; ++i) {
        big[i] = (u8)((i % 5 == 0) ? ' ' : ((i % 3 == 0) ? '1' : 'a'));
    }
    Str big_s = str_make(big, big_len);
    (void)syn_detect_lang(big_s);
    SynSpan *big_spans = (SynSpan *)os_mem_alloc((usize)SYN_MAX_SPANS * sizeof(SynSpan));
    i32 bn = syn_tokenize(big_s, SYN_LANG_C, big_spans, SYN_MAX_SPANS);
    test_check_spans_valid(big_spans, bn, SYN_MAX_SPANS, SYN_MAX_INPUT_BYTES);
    os_mem_free(big_spans);
    os_mem_free(big);

    /* Deterministic pseudo-random fuzzing across every language */
    u32 rng = 0xC0DEBABEu;
    u8 fbuf[256];
    for (i32 round = 0; round < 64; ++round) {
        i32 flen = (i32)((rng % 220u) + 1u);
        for (i32 k = 0; k < flen; ++k) {
            rng = rng * 1664525u + 1013904223u;
            u32 r = rng >> 24;
            if (r < 24u) fbuf[k] = (u8)(" \"'`/\\*#-;<>[]{}()@\n\t\0$="[r]);
            else fbuf[k] = (u8)(r);
        }
        Str fs = str_make(fbuf, flen);
        SynLang dl = syn_detect_lang(fs);
        CHECK(dl < SYN_LANG_COUNT);
        SynLang li = (SynLang)(round % SYN_LANG_COUNT);
        i32 n = syn_tokenize(fs, li, spans, 64);
        test_check_spans_valid(spans, n, 64, flen);
    }
}

static void test_codeblock_parse_render_select_copy(void) {
    /* 1. HTML parsing: <pre class="prettyprint"> with <br>, blank line, entities, nested span, unclosed pre, inline code */
    Arena a = arena_create(KB(128));
    Str html = STR(
        "Intro:<br>"
        "<pre class=\"prettyprint\"><br>"
        "#include &lt;stdio.h&gt;<br>"
        "int main(void) {<br>"
        "<br>"
        "\t<span class=\"pln\">printf</span>(&quot;&gt;not greentext https://x.com&quot;);<br>"
        "\treturn 0;<br>"
        "}<br>"
        "</pre><br>"
        "Use <code>foo()</code> or <s><pre class=\"prettyprint\">secret()</pre></s>");

    CommentToken *toks = 0;
    isize ntoks = 0;
    CodeBlock *blocks = 0;
    isize nblocks = 0;
    parse_comment_tokens_ex(&a, html, STR("g"), 100, &toks, &ntoks, &blocks, &nblocks);
    CHECK(nblocks == 3);
    CHECK(blocks[0].is_inline == 0);
    CHECK(blocks[0].lang == SYN_LANG_C);
    CHECK(blocks[0].line_count == 6);
    CHECK(blocks[0].span_count > 4);
    CHECK(str_eq(blocks[0].text,
        STR("#include <stdio.h>\nint main(void) {\n\n\tprintf(\">not greentext https://x.com\");\n\treturn 0;\n}")));
    /* Inline <code>foo()</code> */
    CHECK(blocks[1].is_inline == 1 && str_eq(blocks[1].text, STR("foo()")));
    /* Spoiler-wrapped <pre> */
    CHECK(blocks[2].is_inline == 0 && str_eq(blocks[2].text, STR("secret()")));

    /* Inside <pre>, no TOK_QUOTE or TOK_URL should leak */
    for (isize i = 0; i < ntoks; ++i) {
        if (toks[i].code_block_id == 1) {
            CHECK(toks[i].kind == TOK_CODE || toks[i].kind == TOK_NEWLINE);
        }
        if (toks[i].code_block_id == 3) {
            CHECK(toks[i].spoiler_id > 0);
        }
    }

    /* Unclosed <pre> flushes safely at EOF */
    CommentToken *utoks = 0;
    isize nutoks = 0;
    CodeBlock *ublocks = 0;
    isize nublocks = 0;
    parse_comment_tokens_ex(&a, STR("<pre class=\"prettyprint\">def f():<br>    return 1"), STR("g"), 1,
                            &utoks, &nutoks, &ublocks, &nublocks);
    CHECK(nublocks == 1 && ublocks[0].lang == SYN_LANG_PYTHON && ublocks[0].line_count == 2);
    arena_destroy(&a);

    /* 2. Full Thread Render + [Copy] button + Mouse Selection + Ctrl+C + Ctrl+F + Hovercard */
    g_mock_config_len = 0;
    g_last_clip_text[0] = 0;
    AppState *app = (AppState *)os_mem_calloc(1, sizeof(AppState));
    app_init(app);

    Str tjson = STR(
        "{\"posts\":["
        "{\"no\":800,\"resto\":0,\"time\":1000,\"now\":\"12/29/26\",\"sub\":\"/g/ code\","
        "\"com\":\"Check:<br><pre class=\\\"prettyprint\\\">#include &lt;stdio.h&gt;<br>int main(void) {<br>    return 42;<br>}</pre><br>Done\"}"
        "]}");
    app->tabs[0].history[0].kind = VIEW_THREAD;
    app->tabs[0].history[0].thread_no = 800;
    cstr_copy(app->tabs[0].history[0].board, (isize)sizeof(app->tabs[0].history[0].board), STR("g"));
    app->tabs[0].thread.arena = arena_create(KB(256));
    CHECK(boundary_parse_thread_json(&app->tabs[0].thread, STR("g"), 800, tjson));
    app->tabs[0].has_thread = 1;
    app->tabs[0].layout_gen++;

    const Post *p = &app->tabs[0].thread.posts[0];
    CHECK(p->code_block_count == 1);
    CHECK(p->code_blocks[0].lang == SYN_LANG_C);
    CHECK(chan_post_count_find_matches(p, STR("return 42")) == 1);

    /* Layout inspection (use dedicated arena so app_update_and_render frame resets don't clobber cl) */
    Arena lay_a = arena_create(KB(32));
    CommentLayout cl = layout_comment_tokens(&lay_a, app, p, 800, 13, &app->tabs[0], 1, 0);
    CHECK(cl.code_box_count == 1);
    CHECK(cl.code_boxes[0].gutter_w > 0);
    CHECK(cl.code_boxes[0].w >= CODE_BOX_MIN_W);
    CHECK(cl.code_boxes[0].h > cl.code_boxes[0].hdr_h + 40);

    i32 W = 1280;
    i32 H = 720;
    u32 *fb = (u32 *)os_mem_calloc((usize)W * (usize)H, sizeof(u32));
    SwCanvas canvas = {0};
    OS_Input inp = {0};
    inp.win_w = W;
    inp.win_h = H;
    inp.focused = 1;
    inp.mouse_in_window = 1;

    /* Initial render */
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.0);
    CHECK(app->tabs[0].post_heights[0] > 80);

    /* Verify code_bg & code_hdr_bg pixels are actually painted in the framebuffer */
    const ThemePalette *th = app_theme(app);
    u32 hdr_px_col = color_pack_xrgb(th->code_hdr_bg);
    u32 bg_px_col  = color_pack_xrgb(th->code_bg);
    i32 hdr_cnt = 0;
    i32 bg_cnt = 0;
    for (i32 pi = 0; pi < W * H; ++pi) {
        if (fb[pi] == hdr_px_col) hdr_cnt++;
        if (fb[pi] == bg_px_col) bg_cnt++;
    }
    CHECK(hdr_cnt > 200 && bg_cnt > 400);

    /* Compute OP comment origin to click [Copy] and drag-select inside the code block */
    i32 content_y = (i32)app->tw.tab_bar_h + (i32)app->tw.top_bar_h;
    i32 op_com_x0 = 8 + 10 + 32;
    i32 text_px = 13;
    OS_FontMetrics fm_txt = os_font_metrics(OS_FONT_REGULAR, text_px);
    i32 hdr_line_h = fm_txt.line_height + 2;
    i32 op_com_y0 = content_y + 6 + 6 + hdr_line_h + 8;

    CodeBlockBox box = cl.code_boxes[0];
    /* Click [Copy] at top-right of code block header */
    inp.mouse_x = op_com_x0 + box.x + box.w - CODE_HDR_PAD_X - 10;
    inp.mouse_y = op_com_y0 + box.y + box.hdr_h / 2;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.1);
    CHECK(app->copied_code_block_id == 1);
    CHECK(app->selection.state == SEL_IDLE);
    CHECK(str_eq(str_from_cstr(g_last_clip_text),
                 STR("#include <stdio.h>\nint main(void) {\n    return 42;\n}")));

    /* Release mouse, then drag-select from start of line 3 ("    return 42;") to past end of line 4 ("}") */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.15);

    const CommentRun *run_l3 = 0;
    const CommentRun *run_l4 = 0;
    for (isize ri = 0; ri < cl.run_count; ++ri) {
        if (cl.runs[ri].code_line_no == 3) run_l3 = &cl.runs[ri];
        if (cl.runs[ri].code_line_no == 4) run_l4 = &cl.runs[ri];
    }
    CHECK(run_l3 != 0 && run_l4 != 0);

    inp.mouse_x = op_com_x0 + run_l3->x;
    inp.mouse_y = op_com_y0 + run_l3->y + run_l3->h / 2;
    inp.btn_down[OS_MBTN_LEFT] = 1;
    inp.btn_pressed[OS_MBTN_LEFT] = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.2);
    CHECK(app->selection.state == SEL_DRAGGING);

    /* Drag far right on short line 4 ("}") — must select to end of "}" without snapping up to line 3! */
    inp.btn_pressed[OS_MBTN_LEFT] = 0;
    inp.mouse_x = op_com_x0 + run_l4->x + 160;
    inp.mouse_y = op_com_y0 + run_l4->y + run_l4->h / 2;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.25);

    /* Release -> SEL_ACTIVE */
    inp.btn_down[OS_MBTN_LEFT] = 0;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.3);
    CHECK(app->selection.state == SEL_ACTIVE);

    /* Verify selection highlight is visible on top of code_bg! */
    u32 sel_blended = blend_xrgb(bg_px_col, th->selection_bg.r, th->selection_bg.g, th->selection_bg.b, th->selection_bg.a);
    i32 sel_px_cnt = 0;
    for (i32 pi = 0; pi < W * H; ++pi) {
        if (fb[pi] == sel_blended) sel_px_cnt++;
    }
    CHECK(sel_px_cnt > 40);

    /* Press Ctrl+C -> copies exact selected code lines */
    g_last_clip_text[0] = 0;
    OS_KeyEvent copy_ev = { OS_KEY_C, OS_MOD_CTRL };
    inp.keys[0] = copy_ev;
    inp.key_count = 1;
    canvas_init(&canvas, fb, W, H);
    app_update_and_render(app, &inp, &canvas, 1.35);
    inp.key_count = 0;
    CHECK(str_eq(str_from_cstr(g_last_clip_text), STR("    return 42;\n}")));

    /* Hovercard preview of a post with a code block renders cleanly */
    app->hover_quote.active = 1;
    app->hover_quote.target_no = 800;
    app->hover_quote.anchor_x = 100;
    app->hover_quote.anchor_y = 200;
    b32 rd = 0;
    canvas_init(&canvas, fb, W, H);
    draw_quote_hovercard(app, &app->tabs[0], &canvas, rect_make(0, 0, W, H), &inp, 1.4, &rd);

    arena_destroy(&lay_a);
    os_mem_free(fb);
    app_shutdown(app);
    os_mem_free(app);
}
