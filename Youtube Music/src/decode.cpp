#include "decode.h"
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
}
#include <cstring>
#include <algorithm>
struct Input{int64_t size;const ByteReader &read;int64_t pos=0;};
static int rd(void *opaque,uint8_t *out,int n){auto&i=*(Input*)opaque;if(i.pos>=i.size)return AVERROR_EOF;int k=i.read(i.pos,out,(int)std::min<int64_t>(n,i.size-i.pos));if(k<0)return AVERROR(EIO);if(!k)return AVERROR_EOF;i.pos+=k;return k;}
static int64_t seek(void *opaque,int64_t off,int whence){auto&i=*(Input*)opaque;if(whence&AVSEEK_SIZE)return i.size;whence&=~AVSEEK_FORCE;int64_t p=whence==SEEK_SET?off:whence==SEEK_CUR?i.pos+off:whence==SEEK_END?i.size+off:-1;if(p<0||p>i.size)return AVERROR(EINVAL);i.pos=p;return p;}
bool decode_audio(const std::vector<unsigned char>&bytes,const PcmSink &sink,std::string &error,double start_s,double *started_at){
 ByteReader read=[&bytes](int64_t pos,uint8_t *out,int n){size_t k=std::min((size_t)n,bytes.size()-(size_t)pos);memcpy(out,bytes.data()+pos,k);return (int)k;};
 return decode_audio((int64_t)bytes.size(),read,sink,error,start_s,started_at);
}
bool decode_audio(int64_t size,const ByteReader &read,const PcmSink &sink,std::string &error,double start_s,double *started_at){
 av_log_set_level(AV_LOG_ERROR);if(started_at)*started_at=0;
 Input input{size,read};AVFormatContext *fmt=avformat_alloc_context();AVCodecContext *dec=nullptr;SwrContext *swr=nullptr;AVFrame *frame=av_frame_alloc();AVPacket *pkt=av_packet_alloc();
 AVIOContext *io=avio_alloc_context((unsigned char*)av_malloc(32768),32768,0,&input,rd,nullptr,seek);bool success=false,cancelled=false;int rc=0;
 if(!fmt||!frame||!pkt||!io){error="decoder: out of memory";goto done;}
 fmt->pb=io;fmt->flags|=AVFMT_FLAG_CUSTOM_IO;
 rc=avformat_open_input(&fmt,nullptr,nullptr,nullptr);if(rc<0)goto done;
 rc=avformat_find_stream_info(fmt,nullptr);if(rc<0)goto done;
 {const AVCodec *codec=nullptr;int stream=av_find_best_stream(fmt,AVMEDIA_TYPE_AUDIO,-1,-1,&codec,0);if(stream<0){rc=stream;goto done;}
 dec=avcodec_alloc_context3(codec);if(!dec){rc=AVERROR(ENOMEM);goto done;}
 rc=avcodec_parameters_to_context(dec,fmt->streams[stream]->codecpar);if(rc<0)goto done;dec->thread_count=1;
 rc=avcodec_open2(dec,codec,nullptr);if(rc<0)goto done;
 AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
 rc=swr_alloc_set_opts2(&swr,&stereo,AV_SAMPLE_FMT_S16,48000,&dec->ch_layout,dec->sample_fmt,dec->sample_rate,0,nullptr);if(rc<0)goto done;
 rc=swr_init(swr);if(rc<0)goto done;
 if(start_s>1&&av_seek_frame(fmt,-1,(int64_t)(start_s*AV_TIME_BASE),AVSEEK_FLAG_BACKWARD)>=0){avcodec_flush_buffers(dec);if(started_at)*started_at=start_s;}
 auto receive=[&](){int r;while((r=avcodec_receive_frame(dec,frame))>=0){int count=swr_get_out_samples(swr,frame->nb_samples);std::vector<int16_t> pcm((size_t)count*2);uint8_t*out=(uint8_t*)pcm.data();int n=swr_convert(swr,&out,count,(const uint8_t**)frame->extended_data,frame->nb_samples);av_frame_unref(frame);if(n<0){rc=n;return false;}if(n&&!sink(pcm.data(),(size_t)n)){cancelled=true;return false;}}return r==AVERROR(EAGAIN)||r==AVERROR_EOF;};
 while((rc=av_read_frame(fmt,pkt))>=0){if(pkt->stream_index==stream){rc=avcodec_send_packet(dec,pkt);if(rc<0||!receive()){av_packet_unref(pkt);goto done;}}av_packet_unref(pkt);}
 if(rc!=AVERROR_EOF)goto done;
 rc=avcodec_send_packet(dec,nullptr);if(rc<0||!receive())goto done;
 // Drain resampler delay at end of track, avoiding a cut at the boundary.
 while(swr_get_delay(swr,48000)>0){int16_t pcm[4096];uint8_t*out=(uint8_t*)pcm;int n=swr_convert(swr,&out,2048,nullptr,0);if(n<=0)break;if(!sink(pcm,(size_t)n)){cancelled=true;goto done;}}
 success=true;}
 done:
 if(!success&&error.empty()&&!cancelled){char b[128];av_strerror(rc,b,sizeof b);error=b;}
 swr_free(&swr);avcodec_free_context(&dec);av_packet_free(&pkt);av_frame_free(&frame);if(fmt)avformat_close_input(&fmt);if(io){av_freep(&io->buffer);avio_context_free(&io);}return success;
}
