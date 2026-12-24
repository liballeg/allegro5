/*
 * Allegro audio recording
 */

#include "allegro5/allegro_audio.h"
#include "allegro5/internal/aintern_audio.h"
#include "allegro5/internal/aintern_audio_cfg.h"
#include "allegro5/internal/aintern.h"

ALLEGRO_DEBUG_CHANNEL("audio")

ALLEGRO_STATIC_ASSERT(recorder,
   sizeof(ALLEGRO_AUDIO_RECORDER_EVENT) <= sizeof(ALLEGRO_EVENT));


/* Function: al_create_audio_recorder
 */
ALLEGRO_AUDIO_RECORDER *al_create_audio_recorder(size_t fragment_count,
   unsigned int samples, unsigned int frequency,
   ALLEGRO_AUDIO_DEPTH depth, ALLEGRO_CHANNEL_CONF chan_conf)
{
   size_t i;

   ALLEGRO_AUDIO_RECORDER *r;
   ASSERT(_al_kcm_driver);

   if (!_al_kcm_driver->allocate_recorder) {
      ALLEGRO_ERROR("Audio driver does not support recording.\n");
      return false;
   }

   r = al_calloc(1, sizeof(*r));
   if (!r) {
      ALLEGRO_ERROR("Unable to allocate memory for ALLEGRO_AUDIO_RECORDER\n");
      return false;
   }

   r->fragment_count = fragment_count;
   r->samples = samples;
   r->frequency = frequency,
   r->depth = depth;
   r->chan_conf = chan_conf;

   r->sample_size = al_get_channel_count(chan_conf) * al_get_audio_depth_size(depth);

   r->fragments = al_malloc(r->fragment_count * sizeof(uint8_t *));
   if (!r->fragments) {
      al_free(r);
      ALLEGRO_ERROR("Unable to allocate memory for ALLEGRO_AUDIO_RECORDER fragments\n");
      return false;
   }

   r->fragment_size = r->samples * r->sample_size;
   for (i = 0; i < fragment_count; ++i) {
      r->fragments[i] = al_malloc(r->fragment_size);
      if (!r->fragments[i]) {
         size_t j;
         for (j = 0; j < i; ++j) {
            al_free(r->fragments[j]);
         }
         al_free(r->fragments);
         al_free(r);

         ALLEGRO_ERROR("Unable to allocate memory for ALLEGRO_AUDIO_RECORDER fragments\n");
         return false;
      }
   }

   if (_al_kcm_driver->allocate_recorder(r)) {
      ALLEGRO_ERROR("Failed to allocate recorder from driver\n");
      for (i = 0; i < fragment_count; ++i) {
         al_free(r->fragments[i]);
      }
      al_free(r->fragments);
      al_free(r);
      return false;
   }

   r->is_recording = false;
   r->mutex = al_create_mutex();
   r->cond = al_create_cond();

   al_init_user_event_source(&r->source);

   if (r->thread) {
      /* the driver should have created a thread */
      al_start_thread(r->thread);
   }

   return r;
};

/* Function: al_start_audio_recorder
 */
bool al_start_audio_recorder(ALLEGRO_AUDIO_RECORDER *r)
{
   ALLEGRO_ASSERT(r);

   al_lock_mutex(r->mutex);
   r->is_recording = true;
   al_signal_cond(r->cond);
   al_unlock_mutex(r->mutex);

   return true;
}

/* Function: al_stop_audio_recorder
 */
void al_stop_audio_recorder(ALLEGRO_AUDIO_RECORDER *r)
{
   al_lock_mutex(r->mutex);
   if (r->is_recording) {
      r->is_recording = false;
      al_signal_cond(r->cond);
   }
   al_unlock_mutex(r->mutex);
}

/* Function: al_is_audio_recorder_recording
 */
bool al_is_audio_recorder_recording(ALLEGRO_AUDIO_RECORDER *r)
{
   bool is_recording;

   al_lock_mutex(r->mutex);
   is_recording = r->is_recording;
   al_unlock_mutex(r->mutex);

   return is_recording;
}

/* Function: al_get_audio_recorder_event
 */
ALLEGRO_AUDIO_RECORDER_EVENT *al_get_audio_recorder_event(ALLEGRO_EVENT *event)
{
   ASSERT(event->any.type == ALLEGRO_EVENT_AUDIO_RECORDER_FRAGMENT);
   return (ALLEGRO_AUDIO_RECORDER_EVENT *) event;
}

/* Function: al_get_audio_recorder_event_source
 */
ALLEGRO_EVENT_SOURCE *al_get_audio_recorder_event_source(ALLEGRO_AUDIO_RECORDER *r)
{
   return &r->source;
}

/* Function: al_get_audio_recorder_frequency
 */
unsigned int al_get_audio_recorder_frequency(const ALLEGRO_AUDIO_RECORDER *r)
{
   ASSERT(r);
   return r->frequency;
}

/* Function: al_get_audio_recorder_depth
 */
ALLEGRO_AUDIO_DEPTH al_get_audio_recorder_depth(const ALLEGRO_AUDIO_RECORDER *r)
{
   ASSERT(r);
   return r->depth;
}

/* Function: al_get_audio_recorder_channels
 */
ALLEGRO_CHANNEL_CONF al_get_audio_recorder_channels(const ALLEGRO_AUDIO_RECORDER *r)
{
   ASSERT(r);
   return r->chan_conf;
}

/* Function: al_get_audio_recorder_fragment_count
 */
unsigned int al_get_audio_recorder_fragment_count(const ALLEGRO_AUDIO_RECORDER *r)
{
   ASSERT(r);
   return r->fragment_count;
}

/* Function: al_get_audio_recorder_samples
 */
unsigned int al_get_audio_recorder_samples(const ALLEGRO_AUDIO_RECORDER *r)
{
   ASSERT(r);
   return r->samples;
}

/* Function: al_destroy_audio_recorder
 */
void al_destroy_audio_recorder(ALLEGRO_AUDIO_RECORDER *r)
{
   size_t i;

   if (!r)
      return;

   if (r->thread) {
      al_set_thread_should_stop(r->thread);

      al_lock_mutex(r->mutex);
      r->is_recording = false;
      al_signal_cond(r->cond);
      al_unlock_mutex(r->mutex);

      al_join_thread(r->thread, NULL);
      al_destroy_thread(r->thread);
    }

   if (_al_kcm_driver->deallocate_recorder) {
      _al_kcm_driver->deallocate_recorder(r);
   }

   al_destroy_user_event_source(&r->source);
   al_destroy_mutex(r->mutex);
   al_destroy_cond(r->cond);

   for (i = 0; i < r->fragment_count; ++i) {
      al_free(r->fragments[i]);
   }
   al_free(r->fragments);
   al_free(r);
}
