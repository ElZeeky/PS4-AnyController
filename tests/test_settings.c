/*
 * tests/test_settings.c - the configuration file.
 *
 * These pin the properties the companion app depends on: the documented
 * defaults, a round trip that does not lose a value, useful errors on bad input,
 * and AUTO really meaning "leave the controller family alone".
 */
#include "framework.h"

#include "xcp/settings.h"
#include "xcp/pad_state.h"
#include "xcp/translate.h"

#include <string.h>

static xcp_settings parse_or_fail(const char *text)
{
    xcp_settings s;
    char         err[128];

    xcp_settings_defaults(&s);
    err[0] = '\0';
    XCP_CHECK_EQ_INT(xcp_settings_parse(&s, text, strlen(text), err,
                                        sizeof(err)), 0);
    if (err[0]) {
        xcp_test_fail(__FILE__, __LINE__, "unexpected error: %s", err);
    }
    return s;
}

XCP_TEST(settings_defaults_match_the_documented_file)
{
    xcp_settings s;

    xcp_settings_defaults(&s);

    XCP_CHECK_EQ_HEX(s.schema, XCP_SETTINGS_SCHEMA);
    XCP_CHECK_EQ_INT(s.notifications, 1);
    XCP_CHECK_EQ_INT(s.capture_reports, 400);
    XCP_CHECK_EQ_INT(s.idle_poll_ms, 16);
    XCP_CHECK_EQ_INT(s.stick_deadzone, 15);
    XCP_CHECK_EQ_INT(s.trigger_threshold, 30);
    XCP_CHECK_EQ_INT(s.invert_left_y, XCP_TRI_AUTO);
    XCP_CHECK_EQ_INT(s.invert_right_y, XCP_TRI_AUTO);
    XCP_CHECK_EQ_INT(s.swap_ab, 0);
    XCP_CHECK_EQ_INT(s.swap_xy, 0);
    XCP_CHECK_EQ_INT(s.manba_mode, XCP_TRI_AUTO);
}

XCP_TEST(settings_roundtrip_keeps_every_value)
{
    xcp_settings       before;
    xcp_settings       after;
    char               text[XCP_SETTINGS_TEXT_MAX];
    size_t             len;
    char               err[128];

    xcp_settings_defaults(&before);
    before.notifications     = 0;
    before.capture_reports   = 0;
    before.idle_poll_ms      = 8;
    before.stick_deadzone    = 4;
    before.trigger_threshold = 200;
    before.invert_left_y     = XCP_TRI_OFF;
    before.invert_right_y    = XCP_TRI_ON;
    before.swap_ab           = 1;
    before.swap_xy           = 1;
    before.manba_mode        = XCP_TRI_OFF;

    len = xcp_settings_serialize(&before, text, sizeof(text));
    XCP_CHECK(len > 0);
    XCP_CHECK(len < sizeof(text));

    xcp_settings_defaults(&after);
    err[0] = '\0';
    XCP_CHECK_EQ_INT(xcp_settings_parse(&after, text, len, err, sizeof(err)), 0);

    XCP_CHECK_EQ_INT(after.notifications, 0);
    XCP_CHECK_EQ_INT(after.capture_reports, 0);
    XCP_CHECK_EQ_INT(after.idle_poll_ms, 8);
    XCP_CHECK_EQ_INT(after.stick_deadzone, 4);
    XCP_CHECK_EQ_INT(after.trigger_threshold, 200);
    XCP_CHECK_EQ_INT(after.invert_left_y, XCP_TRI_OFF);
    XCP_CHECK_EQ_INT(after.invert_right_y, XCP_TRI_ON);
    XCP_CHECK_EQ_INT(after.swap_ab, 1);
    XCP_CHECK_EQ_INT(after.swap_xy, 1);
    XCP_CHECK_EQ_INT(after.manba_mode, XCP_TRI_OFF);
}

XCP_TEST(settings_generated_file_has_the_expected_shape)
{
    xcp_settings s;
    char         text[4096];

    xcp_settings_defaults(&s);
    XCP_CHECK(xcp_settings_serialize(&s, text, sizeof(text)) < sizeof(text));

    /* The companion app parses this text; these are the exact lines it needs. */
    XCP_CHECK(strstr(text, "[general]") != NULL);
    XCP_CHECK(strstr(text, "[input]") != NULL);
    XCP_CHECK(strstr(text, "[compat]") != NULL);
    XCP_CHECK(strstr(text, "[performance]") != NULL);
    XCP_CHECK(strstr(text, "schema = 1\n") != NULL);
    XCP_CHECK(strstr(text, "stick_deadzone = 15\n") != NULL);
    XCP_CHECK(strstr(text, "trigger_threshold = 30\n") != NULL);
    XCP_CHECK(strstr(text, "invert_left_y = auto\n") != NULL);
    XCP_CHECK(strstr(text, "manba_layout = auto\n") != NULL);
    XCP_CHECK(strstr(text, "idle_poll_ms = 16\n") != NULL);
}

XCP_TEST(settings_accepts_comments_crlf_and_unknown_keys)
{
    static const char text[] =
        "# a comment\r\n"
        "; another comment\r\n"
        "\r\n"
        "[general]\r\n"
        "schema = 1\r\n"
        "notifications = no\r\n"
        "future_option = 42\r\n"
        "[input]\r\n"
        "stick_deadzone = 20\r\n"
        "invert_left_y = ON\r\n"
        "[unknown_section]\r\n"
        "whatever = true\r\n";

    xcp_settings s = parse_or_fail(text);

    XCP_CHECK_EQ_INT(s.notifications, 0);
    XCP_CHECK_EQ_INT(s.stick_deadzone, 20);
    XCP_CHECK_EQ_INT(s.invert_left_y, XCP_TRI_ON);
    /* Untouched keys keep their defaults. */
    XCP_CHECK_EQ_INT(s.trigger_threshold, XCP_DEFAULT_TRIGGER_THRESHOLD);
    XCP_CHECK_EQ_INT(s.idle_poll_ms, 16);
}

XCP_TEST(settings_rejects_out_of_range_and_names_the_key)
{
    xcp_settings s;
    char         err[128];

    xcp_settings_defaults(&s);
    err[0] = '\0';
    XCP_CHECK_EQ_INT(
        xcp_settings_parse(&s, "[input]\nstick_deadzone = 200\n",
                           strlen("[input]\nstick_deadzone = 200\n"), err,
                           sizeof(err)),
        -1);
    XCP_CHECK(strstr(err, "input.stick_deadzone") != NULL);
    XCP_CHECK(strstr(err, "0..127") != NULL);

    /* The object is untouched after a rejection. */
    XCP_CHECK_EQ_INT(s.stick_deadzone, XCP_DEFAULT_STICK_DEADZONE);
}

XCP_TEST(settings_rejects_junk_values)
{
    xcp_settings s;
    char         err[128];

    xcp_settings_defaults(&s);
    XCP_CHECK_EQ_INT(
        xcp_settings_parse(&s, "[input]\nstick_deadzone = fifteen\n",
                           strlen("[input]\nstick_deadzone = fifteen\n"), err,
                           sizeof(err)),
        -1);

    xcp_settings_defaults(&s);
    XCP_CHECK_EQ_INT(
        xcp_settings_parse(&s, "[general]\nnotifications = maybe\n",
                           strlen("[general]\nnotifications = maybe\n"), err,
                           sizeof(err)),
        -1);

    xcp_settings_defaults(&s);
    XCP_CHECK_EQ_INT(
        xcp_settings_parse(&s, "[performance]\nidle_poll_ms = 1\n",
                           strlen("[performance]\nidle_poll_ms = 1\n"), err,
                           sizeof(err)),
        -1);
}

XCP_TEST(settings_rejects_an_unknown_schema)
{
    xcp_settings s;
    char         err[160];

    xcp_settings_defaults(&s);
    XCP_CHECK_EQ_INT(
        xcp_settings_parse(&s, "[general]\nschema = 9\n",
                           strlen("[general]\nschema = 9\n"), err, sizeof(err)),
        -1);
    XCP_CHECK(strstr(err, "schema") != NULL);
}

XCP_TEST(settings_auto_leaves_the_controller_family_default_alone)
{
    xcp_settings s;
    xcp_config   ds;
    xcp_config   xbox;

    xcp_settings_defaults(&s);

    /* DualSense's default is NOT inverted; AUTO must not change that. */
    xcp_config_for_source(XCP_CTRL_DUALSENSE, XCP_CTRL_NONE, &ds);
    xcp_settings_apply(&s, &ds);
    XCP_CHECK_EQ_INT(ds.invert_left_y, 0);

    /* Xbox's default is inverted; AUTO must not change that either. */
    xcp_config_for_source(XCP_CTRL_XBOX360, XCP_CTRL_NONE, &xbox);
    xcp_settings_apply(&s, &xbox);
    XCP_CHECK_EQ_INT(xbox.invert_left_y, 1);
}

XCP_TEST(settings_explicit_values_override_the_family_default)
{
    xcp_settings s;
    xcp_config   ds;

    xcp_settings_defaults(&s);
    s.invert_left_y     = XCP_TRI_ON;
    s.invert_right_y    = XCP_TRI_ON;
    s.stick_deadzone    = 3;
    s.trigger_threshold = 90;

    xcp_config_for_source(XCP_CTRL_DUALSENSE, XCP_CTRL_NONE, &ds);
    xcp_settings_apply(&s, &ds);

    XCP_CHECK_EQ_INT(ds.invert_left_y, 1);
    XCP_CHECK_EQ_INT(ds.invert_right_y, 1);
    XCP_CHECK_EQ_INT(ds.stick_deadzone, 3);
    XCP_CHECK_EQ_INT(ds.trigger_threshold, 90);
}

XCP_TEST(settings_manba_override_only_when_not_auto)
{
    xcp_settings s;
    xcp_config   cfg;

    xcp_settings_defaults(&s);

    /* AUTO: the transition rule from xcp_config_for_source survives. */
    xcp_config_for_source(XCP_CTRL_XBOX360, XCP_CTRL_SWITCH_PRO, &cfg);
    xcp_settings_apply(&s, &cfg);
    XCP_CHECK_EQ_INT(cfg.manba_post_switch_layout, 1);

    /* OFF: the user turned the workaround off even after a Switch session. */
    s.manba_mode = XCP_TRI_OFF;
    xcp_config_for_source(XCP_CTRL_XBOX360, XCP_CTRL_SWITCH_PRO, &cfg);
    xcp_settings_apply(&s, &cfg);
    XCP_CHECK_EQ_INT(cfg.manba_post_switch_layout, 0);

    /* ON: forced even on a clean Xbox reconnect. */
    s.manba_mode = XCP_TRI_ON;
    xcp_config_for_source(XCP_CTRL_XBOX360, XCP_CTRL_XBOX360, &cfg);
    xcp_settings_apply(&s, &cfg);
    XCP_CHECK_EQ_INT(cfg.manba_post_switch_layout, 1);
}

XCP_TEST(settings_revision_is_stable_and_changes_with_content)
{
    const char *a = "[input]\nstick_deadzone = 15\n";
    const char *b = "[input]\nstick_deadzone = 16\n";
    uint32_t    rev_a;
    uint32_t    rev_b;
    char        hex[16];

    rev_a = xcp_settings_revision(a, strlen(a));
    rev_b = xcp_settings_revision(b, strlen(b));

    XCP_CHECK(rev_a != 0);
    XCP_CHECK(rev_a != rev_b);
    XCP_CHECK_EQ_HEX(xcp_settings_revision(a, strlen(a)), rev_a);
    XCP_CHECK_EQ_HEX(xcp_settings_revision(NULL, 0), 0);

    xcp_settings_format_revision(rev_a, hex, sizeof(hex));
    XCP_CHECK_EQ_INT(strlen(hex), 8);
}

XCP_TEST(settings_serialize_reports_the_needed_size_when_clipped)
{
    xcp_settings s;
    char         small[24];
    size_t       needed;

    xcp_settings_defaults(&s);
    needed = xcp_settings_serialize(&s, small, sizeof(small));

    XCP_CHECK(needed > sizeof(small));
    XCP_CHECK_EQ_INT(small[sizeof(small) - 1], '\0');
}

XCP_TEST(settings_button_map_roundtrip_and_simultaneous_swaps)
{
    const char input[] = "[buttons]\nCross = Circle\nCircle = Cross\nShare = Disabled\n"
                         "[hid_buttons]\n24 = Disabled\n17 = Triangle\n"
                         "[hid_axes]\nRight X = Rx\nR2 = Off\n";
    xcp_settings initial, restored;
    xcp_config config;
    char serialized[XCP_SETTINGS_TEXT_MAX];

    xcp_settings_defaults(&initial);
    xcp_settings_defaults(&restored);
    XCP_CHECK_EQ_INT(xcp_settings_parse(&initial, input, sizeof(input) - 1, NULL, 0), 0);
    size_t size = xcp_settings_serialize(&initial, serialized, sizeof(serialized));
    XCP_CHECK(size < sizeof(serialized));
    XCP_CHECK_EQ_INT(xcp_settings_parse(&restored, serialized, size, NULL, 0), 0);
    XCP_CHECK_EQ_INT(restored.hid_button_map[23], XCP_REMAP_DISABLED);
    XCP_CHECK_EQ_HEX(xcp_remap_bit(restored.hid_button_map[16]), XCP_BTN_TRIANGLE);
    XCP_CHECK_EQ_INT(restored.hid_axis_map[2], 4);
    XCP_CHECK_EQ_INT(restored.hid_axis_map[5], XCP_HID_AXIS_OFF);
    xcp_config_default(&config);
    uint32_t buttons = XCP_BTN_CROSS | XCP_BTN_CIRCLE | XCP_BTN_SHARE | XCP_BTN_R2;
    XCP_CHECK_EQ_HEX(xcp_remap_buttons(buttons, config.button_map), buttons);
    xcp_settings_apply(&restored, &config);
    XCP_CHECK_EQ_HEX(xcp_remap_buttons(XCP_BTN_CROSS, config.button_map), XCP_BTN_CIRCLE);
    XCP_CHECK_EQ_HEX(xcp_remap_buttons(XCP_BTN_CIRCLE, config.button_map), XCP_BTN_CROSS);
    XCP_CHECK_EQ_HEX(xcp_remap_buttons(buttons, config.button_map), buttons & ~XCP_BTN_SHARE);
    const char bad[] = "[buttons]\nCross = Default\nShare = Bad destination\n";
    XCP_CHECK_EQ_INT(xcp_settings_parse(&restored, bad, sizeof(bad) - 1, NULL, 0), -1);
    XCP_CHECK_EQ_INT(restored.button_map[0], initial.button_map[0]);
}

void xcp_register_settings_tests(void)
{
    XCP_RUN(settings_defaults_match_the_documented_file);
    XCP_RUN(settings_roundtrip_keeps_every_value);
    XCP_RUN(settings_generated_file_has_the_expected_shape);
    XCP_RUN(settings_accepts_comments_crlf_and_unknown_keys);
    XCP_RUN(settings_rejects_out_of_range_and_names_the_key);
    XCP_RUN(settings_rejects_junk_values);
    XCP_RUN(settings_rejects_an_unknown_schema);
    XCP_RUN(settings_auto_leaves_the_controller_family_default_alone);
    XCP_RUN(settings_explicit_values_override_the_family_default);
    XCP_RUN(settings_manba_override_only_when_not_auto);
    XCP_RUN(settings_revision_is_stable_and_changes_with_content);
    XCP_RUN(settings_serialize_reports_the_needed_size_when_clipped);
    XCP_RUN(settings_button_map_roundtrip_and_simultaneous_swaps);
}
