// SPDX-License-Identifier: GPL-3.0-or-later
// After miami-ytradio.
#include "decode.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
}
#include <algorithm>
#include <vector>

namespace {
constexpr int kRate = 48000, kIoBuffer = 32768, kBroken = 50; // kBroken: packets in a row, about a second

struct Input { int64_t size; const ByteReader &read; int64_t pos = 0; };
int read_input(void *opaque, uint8_t *out, int n) {
    Input &in = *static_cast<Input *>(opaque);
    if (in.pos >= in.size) return AVERROR_EOF;
    const int k = in.read(in.pos, out, int(std::min<int64_t>(n, in.size - in.pos)));
    if (k < 0) return AVERROR(EIO);
    if (!k) return AVERROR_EOF;
    in.pos += k;
    return k;
}
int64_t seek_input(void *opaque, int64_t offset, int whence) {
    Input &in = *static_cast<Input *>(opaque);
    if (whence & AVSEEK_SIZE) return in.size;
    whence &= ~AVSEEK_FORCE;
    const int64_t to = whence == SEEK_SET ? offset : whence == SEEK_CUR ? in.pos + offset : whence == SEEK_END ? in.size + offset : -1;
    if (to < 0 || to > in.size) return AVERROR(EINVAL);
    return in.pos = to;
}

struct Decoder {
    AVIOContext *io = nullptr;
    AVFormatContext *file = nullptr;
    AVCodecContext *codec = nullptr;
    SwrContext *resampler = nullptr;
    AVFrame *frame = av_frame_alloc();
    AVPacket *packet = av_packet_alloc();
    int stream = -1, channels = 0, format = 0;
    bool stopped = false; // by the sink

    ~Decoder() {
        swr_free(&resampler);
        avcodec_free_context(&codec);
        av_packet_free(&packet);
        av_frame_free(&frame);
        avformat_close_input(&file);
        if (io) { av_freep(&io->buffer); avio_context_free(&io); }
    }
    // These return an FFmpeg error code, >= 0 = fine
    int open(Input &in) {
        unsigned char *buffer = static_cast<unsigned char *>(av_malloc(kIoBuffer));
        io = buffer ? avio_alloc_context(buffer, kIoBuffer, 0, &in, read_input, nullptr, seek_input) : nullptr;
        if (!io) av_free(buffer);
        file = avformat_alloc_context();
        if (!io || !file || !frame || !packet) return AVERROR(ENOMEM);
        file->pb = io;
        file->flags |= AVFMT_FLAG_CUSTOM_IO;
        int rc = avformat_open_input(&file, nullptr, nullptr, nullptr);
        if (rc < 0 || (rc = avformat_find_stream_info(file, nullptr)) < 0) return rc;
        const AVCodec *kind = nullptr;
        if ((stream = av_find_best_stream(file, AVMEDIA_TYPE_AUDIO, -1, -1, &kind, 0)) < 0) return stream;
        if (!(codec = avcodec_alloc_context3(kind))) return AVERROR(ENOMEM);
        if ((rc = avcodec_parameters_to_context(codec, file->streams[stream]->codecpar)) < 0) return rc;
        codec->thread_count = 1;
        if ((rc = avcodec_open2(codec, kind, nullptr)) < 0) return rc;
        channels = codec->ch_layout.nb_channels;
        format = codec->sample_fmt;
        const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
        rc = swr_alloc_set_opts2(&resampler, &stereo, AV_SAMPLE_FMT_S16, kRate, &codec->ch_layout, codec->sample_fmt, codec->sample_rate, 0, nullptr);
        return rc < 0 ? rc : swr_init(resampler);
    }
    bool seek(double seconds) {
        if (av_seek_frame(file, -1, int64_t(seconds * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD) < 0) return false;
        avcodec_flush_buffers(codec);
        return true;
    }
    // Hands packet (null = the end of the file) to the codec and everything that comes out of it to the sink
    int decode(const AVPacket *p, const PcmSink &sink) {
        int rc = avcodec_send_packet(codec, p);
        if (rc < 0) return rc;
        while ((rc = avcodec_receive_frame(codec, frame)) >= 0) {
            if (frame->ch_layout.nb_channels < channels || frame->format != format) { av_frame_unref(frame); return AVERROR_INVALIDDATA; } // after a broken packet: the resampler would read past it
            const int room = swr_get_out_samples(resampler, frame->nb_samples);
            if (room < 0) return room;
            pcm.resize(size_t(room) * 2);
            uint8_t *out = reinterpret_cast<uint8_t *>(pcm.data());
            const int n = swr_convert(resampler, &out, room, const_cast<const uint8_t **>(frame->extended_data), frame->nb_samples);
            av_frame_unref(frame);
            if (n < 0) return n;
            if (n && !sink(pcm.data(), size_t(n))) { stopped = true; return AVERROR_EXIT; }
        }
        return rc == AVERROR(EAGAIN) || rc == AVERROR_EOF ? 0 : rc;
    }
    int play(const PcmSink &sink) {
        int rc, broken = 0;
        while ((rc = av_read_frame(file, packet)) >= 0) {
            const bool ours = packet->stream_index == stream;
            const int done = ours ? decode(packet, sink) : 0;
            av_packet_unref(packet);
            if (done < 0 && !stopped && done != AVERROR(ENOMEM) && ++broken < kBroken) continue; // a moment is missing, the song goes on
            if (done < 0) return done;
            if (ours) broken = 0;
        }
        if (rc != AVERROR_EOF) return rc;
        if ((rc = decode(nullptr, sink)) < 0 && stopped) return rc;
        // What the resampler still holds, or the last moment of the song would be cut off
        while (swr_get_delay(resampler, kRate) > 0) {
            pcm.resize(4096);
            uint8_t *out = reinterpret_cast<uint8_t *>(pcm.data());
            const int n = swr_convert(resampler, &out, 2048, nullptr, 0);
            if (n <= 0) break;
            if (!sink(pcm.data(), size_t(n))) { stopped = true; return AVERROR_EXIT; }
        }
        return 0;
    }

private:
    std::vector<int16_t> pcm;
};
} // namespace

bool decode_audio(int64_t size, const ByteReader &read, const PcmSink &sink, std::string &error, double start_s, double *started_at) {
    av_log_set_level(AV_LOG_ERROR);
    *started_at = 0;
    Input in{size, read};
    Decoder d;
    int rc = d.open(in);
    if (rc >= 0) {
        if (start_s > 1 && d.seek(start_s)) *started_at = start_s;
        rc = d.play(sink);
    }
    if (rc < 0 && !d.stopped && error.empty()) {
        char text[128];
        av_strerror(rc, text, sizeof text);
        error = text;
    }
    return rc >= 0;
}
