// FFmpeg's functions, looked up while running, and only in the media process: without FFmpeg's files
// the browser still starts, only without media.
#pragma once
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>

#define FF_UTIL(X) X(av_buffer_create) X(av_dict_set) X(av_dict_free) X(av_free) X(av_freep) X(av_frame_alloc) X(av_frame_free) \
    X(av_log_set_level) X(av_malloc) X(av_channel_layout_default)
#define FF_CODEC(X) X(av_packet_alloc) X(av_packet_free) X(av_packet_move_ref) X(av_packet_unref) X(av_packet_ref) X(av_packet_new_side_data) X(avcodec_alloc_context3) X(avcodec_find_decoder) \
    X(avcodec_flush_buffers) X(avcodec_free_context) X(avcodec_open2) X(avcodec_parameters_to_context) \
    X(avcodec_receive_frame) X(avcodec_send_packet)
#define FF_FORMAT(X) X(av_find_best_stream) X(av_find_input_format) X(av_read_frame) X(avformat_alloc_context) X(avformat_close_input) \
    X(avformat_find_stream_info) X(avformat_open_input) X(avformat_seek_file) X(avio_alloc_context) X(avio_closep) \
    X(avio_context_free) X(avio_open2) X(avio_read_partial) X(avio_seek) X(avio_size)
#define FF_RESAMPLE(X) X(swr_alloc_set_opts2) X(swr_convert) X(swr_free) X(swr_get_delay) X(swr_init)
#define FF_SCALE(X) X(sws_alloc_context) X(sws_free_context) X(sws_scale_frame)

#define FF_MEMBER(name) __typeof__(&name) name;
typedef struct { FF_UTIL(FF_MEMBER) FF_CODEC(FF_MEMBER) FF_FORMAT(FF_MEMBER) FF_RESAMPLE(FF_MEMBER) FF_SCALE(FF_MEMBER) } FFmpeg;

extern FFmpeg ff;
extern int ff_ready;    // 0 when FFmpeg isn't there
void *ff_load(void);    // Once, before any player. Takes up to a second. Returns the library avformat
