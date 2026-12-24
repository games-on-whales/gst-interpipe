/* GStreamer
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public
 * License along with this library; if not, write to the
 * Free Software Foundation, Inc., 59 Temple Place - Suite 330,
 * Boston, MA 02111-1307, USA.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <gst/check/gstcheck.h>

typedef struct
{
  GstElement *intersrc;
  GThread *first;
  GThread *second;
} SwitchData;

static gpointer
second_switch (gpointer data)
{
  g_object_set (data, "listen-to", "sink2", NULL);
  return NULL;
}

/* The first switch asks for the downstream caps while it adds the listener to
 * the node. Start the second switch there, so that the two overlap. */
static GstPadProbeReturn
caps_query_probe (GstPad * pad, GstPadProbeInfo * info, gpointer user_data)
{
  SwitchData *data = user_data;

  if (GST_QUERY_TYPE (GST_PAD_PROBE_INFO_QUERY (info)) == GST_QUERY_CAPS
      && g_thread_self () == data->first && !data->second) {
    data->second = g_thread_new ("second-switch", second_switch,
        data->intersrc);
    g_usleep (100 * G_TIME_SPAN_MILLISECOND);
  }

  return GST_PAD_PROBE_OK;
}

/*
 * Given an interpipesrc that listens to a node, when two threads switch it to
 * the same other node at the same time and it is then stopped, then it is no
 * longer registered in any node.
 */
GST_START_TEST (interpipe_concurrent_switch_to_same_node)
{
  GstElement *sink1, *sink2, *src;
  GstElement *intersink1, *intersink2;
  SwitchData data = { NULL, };
  GstPad *pad;
  GError *error = NULL;
  guint listeners;

  sink1 =
      gst_parse_launch ("videotestsrc is-live=true ! interpipesink name=sink1",
      &error);
  fail_if (error);
  sink2 =
      gst_parse_launch ("videotestsrc is-live=true ! interpipesink name=sink2",
      &error);
  fail_if (error);
  src =
      gst_parse_launch
      ("interpipesrc name=intersrc listen-to=sink1 ! fakesink async=false",
      &error);
  fail_if (error);

  intersink1 = gst_bin_get_by_name (GST_BIN (sink1), "sink1");
  intersink2 = gst_bin_get_by_name (GST_BIN (sink2), "sink2");
  data.intersrc = gst_bin_get_by_name (GST_BIN (src), "intersrc");
  data.first = g_thread_self ();

  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_set_state (sink1,
          GST_STATE_PLAYING));
  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_set_state (sink2,
          GST_STATE_PLAYING));
  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_get_state (sink1, NULL,
          NULL, GST_CLOCK_TIME_NONE));
  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_get_state (sink2, NULL,
          NULL, GST_CLOCK_TIME_NONE));
  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_set_state (src,
          GST_STATE_PLAYING));

  pad = gst_element_get_static_pad (data.intersrc, "src");
  gst_pad_add_probe (pad, GST_PAD_PROBE_TYPE_QUERY_DOWNSTREAM |
      GST_PAD_PROBE_TYPE_PUSH, caps_query_probe, &data, NULL);
  gst_object_unref (pad);

  g_object_set (data.intersrc, "listen-to", "sink2", NULL);
  fail_unless (data.second != NULL);
  g_thread_join (data.second);

  g_object_get (intersink2, "num-listeners", &listeners, NULL);
  fail_unless_equals_int (listeners, 1);

  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_set_state (src,
          GST_STATE_NULL));

  g_object_get (intersink1, "num-listeners", &listeners, NULL);
  fail_unless_equals_int (listeners, 0);
  g_object_get (intersink2, "num-listeners", &listeners, NULL);
  fail_unless_equals_int (listeners, 0);

  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_set_state (sink1,
          GST_STATE_NULL));
  fail_if (GST_STATE_CHANGE_FAILURE == gst_element_set_state (sink2,
          GST_STATE_NULL));

  gst_object_unref (intersink1);
  gst_object_unref (intersink2);
  gst_object_unref (data.intersrc);
  gst_object_unref (sink1);
  gst_object_unref (sink2);
  gst_object_unref (src);
}

GST_END_TEST;

static Suite *
gst_interpipe_suite (void)
{
  Suite *suite = suite_create ("Interpipe");
  TCase *tc = tcase_create ("concurrent_switch");

  suite_add_tcase (suite, tc);
  /* Without the fix a run still passes when the first switch ends last */
  tcase_add_loop_test (tc, interpipe_concurrent_switch_to_same_node, 0, 5);

  return suite;
}

GST_CHECK_MAIN (gst_interpipe);
