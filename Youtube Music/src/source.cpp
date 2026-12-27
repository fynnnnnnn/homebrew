#include "source.h"
#include "lang.h"
#include "account.h"
#include "yt/innertube.hpp"
#include "yt/decipher.hpp"
#include "yt/log.hpp"
#include <curl/curl.h>
#include "curl_pool.h"
#ifndef VI_YTM_HOST
#include "console_curl.h"
#endif
#include <set>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstring>
std::string source_id(const std::string &v,const std::string &key){
 std::string s=v;if(v.find("://")!=std::string::npos){auto start=v.find("://")+3;auto end=v.find('/',start);std::string host=v.substr(start,end-start);if(host!="music.youtube.com"&&host!="www.youtube.com"&&host!="youtube.com"&&host!="youtu.be")return {};
  auto q=v.find(key+"=");std::string p=end==std::string::npos?std::string():v.substr(end,v.find_first_of("?#",end)-end);
  if(q!=std::string::npos){q+=key.size()+1;s=v.substr(q,v.find_first_of("&#",q)-q);}else if(key=="v"&&host=="youtu.be"&&end!=std::string::npos)s=v.substr(end+1,v.find_first_of("?#",end+1)-end-1);
  /* vi-ytm 2.0: a podcast's page (music.youtube.com/browse/MPSP<list>, or VL<list>) and one episode's (/podcast/<video>) */
  else if(key=="list"&&(p.rfind("/browse/MPSP",0)==0||p.rfind("/browse/VL",0)==0))s=p.substr(p[8]=='M'?12:10);
  else if(key=="v"&&p.rfind("/podcast/",0)==0)s=p.substr(9);else return {};
 }
 if(s.empty()||s.size()>160)return {};for(unsigned char c:s)if(!isalnum(c)&&c!='_'&&c!='-')return {};return s;
}
static std::string artist_name(std::string a){static const char *const tails[]={" - Topic","VEVO"};for(const char*t:tails){size_t n=strlen(t);if(a.size()>n&&a.compare(a.size()-n,n,t)==0)a.erase(a.size()-n);}while(!a.empty()&&a.back()==' ')a.pop_back();return a;}
static std::string clock_text(double s){int n=(int)s;if(n<=0)return {};char b[24];if(n>=3600)snprintf(b,sizeof b,"%d:%02d:%02d",n/3600,n/60%60,n%60);else snprintf(b,sizeof b,"%d:%02d",n/60,n%60);return b;}
bool source_playlist(const std::string &v,std::string &name,std::string &error,const std::function<bool(const std::vector<Track>&)> &page){
 name.clear();std::string id=source_id(v,"list");
 if(id.empty()){id=source_id(v,"v");if(id.size()==11){page({{id,id,{}}});return true;}error=L("Kein gültiger Playlist- oder Song-Link von YouTube","Not a valid YouTube playlist or song link");return false;}
 std::string token=account_token();
 if(!token.empty()){std::string e;if(account_playlist(token,id,name,e,page))return true;yt::log::line("playlist through the account failed (%s): anonymous",e.c_str());}
 name=public_playlist_name(id);
 yt::InnerTube y;y.set_timeout(8);std::vector<Track> tracks;std::set<std::string> seen;
 yt::FeedPage fp;std::string token2;std::set<std::string> tokens;
 for(int i=0;i<20;i++){if(!y.playlist(id,&fp,token2)){if(tracks.empty()){error=fp.error.empty()?L("YouTube hat die Playlist nicht geliefert","YouTube did not return the playlist"):fp.error;return false;}break;}
  size_t before=tracks.size();
  for(auto &item:fp.items)if(item.video_id.size()==11&&seen.insert(item.video_id).second)tracks.push_back({item.video_id,item.title,artist_name(item.author),clock_text(item.length_s)});
  if(tracks.size()>before&&!page(tracks))return true;
  token2=fp.continuation;if(token2.empty()||!tokens.insert(token2).second||tracks.size()>=1000)break;
 }
 if(tracks.empty()){error=L("Die Playlist ist leer, privat oder YouTube hat sie nicht geliefert","The playlist is empty, private, or YouTube did not return it");return false;}return true;
}
std::vector<Found> source_search(const std::string &q,std::string &error){
 std::vector<Found> out;std::string token=account_token();
 for(int pass=token.empty()?1:0;pass<2&&out.empty();pass++){
  yt::InnerTube y;y.set_timeout(8);if(pass==0)y.set_access_token(token);yt::FeedPage fp;
  if(!y.search(q,&fp)){error=fp.error.empty()?L("YouTube hat nicht auf die Suche geantwortet","YouTube did not answer the search"):fp.error;continue;}
  std::set<std::string> seen;
  for(auto &it:fp.items){if(it.video_id.size()!=11||it.live||it.length_s>1200||!seen.insert(it.video_id).second)continue;
   out.push_back({it.video_id,it.title,artist_name(it.author),it.thumbnail_url});if(out.size()>=20)break;}
 }
 if(!out.empty())error.clear();else if(error.empty())error=L("Keine Treffer","No results");
 yt::log::line("search: %zu songs",out.size());return out;
}
struct Transfer{Song *song;const std::atomic<unsigned>*generation;unsigned expected;};
static size_t collect(char *p,size_t a,size_t b,void *opaque){auto&t=*(Transfer*)opaque;size_t n=a*b;if(t.generation->load()!=t.expected||n>160u*1024*1024-t.song->bytes.size())return 0;t.song->bytes.insert(t.song->bytes.end(),p,p+n);return n;}
static int progress(void *opaque,curl_off_t,curl_off_t,curl_off_t,curl_off_t){auto&t=*(Transfer*)opaque;return t.generation->load()!=t.expected;}
/* One song's audio, whole, in memory (decode.cpp plays it from there).
   vi-ytm 1.0.6:
   - pass 0 asks only the client that answered last time (it used to ask all five on every song, four refused);
   - a 403 on a format ends that answer (its other formats got 403 too, radio.log of issue #13): the next pass asks
     YouTube again for fresh links, from every client;
   - songs that need the age check get a last pass through the signed-in account;
   - long videos (full radio station recordings, an hour or more) fit: the best format up to 48 MB, else the smallest up
     to 160 MB (6 h at the lowest bitrate). */
static const size_t kSongMax=160u*1024*1024,kSongGood=48u*1024*1024;
/* vi-ytm 1.0.6 (console 2026-12-10: a new station took ~8 s to start, the whole 38 MB recording downloaded first): a
   long recording streams in 1 MB pieces. The piece the decoder waits for comes first (with the ones after it); the ones
   after it follow (a window, below). The fetcher thread stops once the song is
   no longer held by anyone (skipped, replaced). */
static const size_t kPiece=1024*1024;
/* How long a failed transfer is worth another try: no connection (or it broke off) 10 min, YouTube in trouble 10 s */
static const int kNoConnection=600,kTrouble=10;
static int retry_for(bool broke_off,long status){return broke_off?kNoConnection:status==429||status>=500?kTrouble:0;}
struct Remote{
 std::string url,id;int itag=0;int64_t size=0;std::mutex m;std::condition_variable cv;
 std::vector<std::vector<unsigned char>> piece;size_t want=0;bool failed=false;int retry=0;
};
int64_t remote_size(Remote &r){return r.size;}
static size_t into_vec(char *p,size_t a,size_t b,void *o){auto&v=*(std::vector<unsigned char>*)o;size_t n=a*b;if(v.size()+n>kPiece+65536)return 0;v.insert(v.end(),p,p+n);return n;}
static bool fetch_piece(const std::string &url,int64_t size,size_t k,std::vector<unsigned char> &out,long &status){
 out.clear();int64_t first=(int64_t)(k*kPiece),last=std::min<int64_t>(first+(int64_t)kPiece,size)-1;std::string range=std::to_string(first)+"-"+std::to_string(last);
 CURL*c=curl_take();if(!c)return false;
#ifndef VI_YTM_HOST
 console_curl_setup(c);
#endif
 curl_easy_setopt(c,CURLOPT_URL,url.c_str());curl_easy_setopt(c,CURLOPT_RANGE,range.c_str());curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(c,CURLOPT_MAXREDIRS,3L);curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,8L);curl_easy_setopt(c,CURLOPT_TIMEOUT,30L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,1024L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,10L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,into_vec);curl_easy_setopt(c,CURLOPT_WRITEDATA,&out);
 CURLcode rc=curl_easy_perform(c);status=0;curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);curl_give(c);
 return rc==CURLE_OK&&status==206&&(int64_t)out.size()==last-first+1;
}
/* only a window is kept: the pieces from the one being read to kAhead after it are fetched, and at most kKeep are held
   (the farthest from the reading point go first), so a 6 h station takes ~24 MB, not 130 */
static const size_t kAhead=12,kKeep=24;
/* a fresh link for the same recording in the same format (same itag and size, so the pieces stay where they were):
   YouTube can refuse a link after its first piece (console 2026-12-10, CSR 103.9: piece 1 http 403, the station was
   skipped). Empty when YouTube gives none. */
static std::string fresh_url(const std::string &id,int itag,int64_t size){
 for(int pass=0;pass<2;pass++){
  yt::InnerTube y;y.set_timeout(8);if(pass==0)y.set_first_answer(true);std::vector<yt::VideoInfo> variants;std::string e;
  if(!y.player_variants(id,&variants,&e))continue;
  for(auto&v:variants){yt::Descrambler d;
   for(auto&f:v.formats){if(f.itag!=itag||f.content_length!=size)continue;std::string url=f.url;
    if(f.ciphered){if(!d.ready()&&!d.prepare(v.player_js_url,&e))continue;url=d.descramble(f.cipher_url,f.cipher_s,f.cipher_sp,&e);}
    if(!url.empty())return url;}}
 }
 return {};
}
static void fetcher(std::shared_ptr<Remote> r){
 size_t n=r->piece.size(),held=1;int fails=0,fresh=0;
 for(;;){
  if(r.use_count()==1){yt::log::line("stream: dropped");return;}
  size_t k=n;
  {std::unique_lock<std::mutex> l(r->m);
   for(size_t i=r->want;i<n&&i<r->want+kAhead;i++)if(r->piece[i].empty()){k=i;break;}
   if(k==n){r->cv.wait_for(l,std::chrono::milliseconds(300));continue;}}   /* the window is full: wait for the reader */
  std::vector<unsigned char> v;long status=0;
  if(!fetch_piece(r->url,r->size,k,v,status)){
   if(status==403&&fresh<3){fresh++;std::string u=fresh_url(r->id,r->itag,r->size);yt::log::line("stream: piece %zu http 403: %s",k,u.empty()?"no fresh link":"fresh link");if(!u.empty()){r->url=u;continue;}}
   if(++fails<4){std::this_thread::sleep_for(std::chrono::milliseconds(500*fails));continue;}
   yt::log::line("stream: piece %zu failed (http %ld)",k,status);std::lock_guard<std::mutex> l(r->m);r->failed=true;r->retry=retry_for(status==0||status==206,status);r->cv.notify_all();return;}
  fails=0;std::lock_guard<std::mutex> l(r->m);r->piece[k]=std::move(v);held++;
  while(held>kKeep){size_t away=n,dist=0;for(size_t i=1;i<n;i++)if(!r->piece[i].empty()&&!(i>=r->want&&i<r->want+kAhead)){size_t d=i>r->want?i-r->want:r->want-i;if(d>=dist){dist=d;away=i;}}
   if(away==n)break;std::vector<unsigned char>().swap(r->piece[away]);held--;}   /* piece 0 (the header) stays */
  r->cv.notify_all();
 }
}
int remote_retry(Remote &r){std::lock_guard<std::mutex> l(r.m);return r.retry;}
int remote_read(Remote &r,int64_t pos,uint8_t *out,int n,const std::function<bool()> &stop){
 if(pos>=r.size)return 0;size_t k=(size_t)pos/kPiece;std::unique_lock<std::mutex> l(r.m);
 if(r.want!=k){r.want=k;r.cv.notify_all();}
 const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(45);
 while(r.piece[k].empty()){   /* in short steps: a skipped song must not hold up the next one */
  if(r.failed||stop())return -1;
  if(std::chrono::steady_clock::now()>until){r.retry=kNoConnection;return -1;}
  r.cv.wait_for(l,std::chrono::milliseconds(50));}
 size_t off=(size_t)pos%kPiece,m=std::min((size_t)n,r.piece[k].size()-off);memcpy(out,r.piece[k].data()+off,m);return (int)m;
}
/* the first piece decides whether the link works (a 403 tries the next format / answer, like a whole download) */
static bool stream_format(Song &song,const std::string &url,const yt::Format &f,const yt::VideoInfo &v,const Track &track,long &status,std::string &error){
 auto r=std::make_shared<Remote>();r->url=url;r->id=track.id;r->itag=f.itag;r->size=f.content_length;r->piece.resize((size_t)((f.content_length+(long long)kPiece-1)/(long long)kPiece));
 if(!fetch_piece(url,r->size,0,r->piece[0],status)){yt::log::line("stream client=%s itag=%d http=%ld: first piece failed",v.client.c_str(),f.itag,status);song.retry=retry_for(status==0||status==206,status);error="YouTube audio HTTP "+std::to_string(status);return false;}
 yt::log::line("stream client=%s itag=%d size=%lld (%zu pieces)",v.client.c_str(),f.itag,f.content_length,r->piece.size());
 song.bytes.clear();song.remote=r;std::thread(fetcher,r).detach();return true;
}
static const long long kStreamFrom=8ll*1024*1024;   /* longer than this (about 8 min of audio): streamed */
static bool fetch_format(Song &song,const std::string &url,const yt::Format &f,const yt::VideoInfo &v,const Track &track,
                         const std::atomic<unsigned> &generation,unsigned expected,long &status,std::string &error){
 song.bytes.clear();
 CURLcode rc=CURLE_OK;status=0;bool complete=false;
 const size_t chunk=1024*1024;
 if(f.content_length>0)song.bytes.reserve((size_t)f.content_length);
 while(song.bytes.size()<kSongMax){
  size_t before=song.bytes.size();
  if(f.content_length>0&&before>=(size_t)f.content_length){complete=true;break;}
  size_t last=before+chunk-1;if(f.content_length>0&&last>=(size_t)f.content_length)last=(size_t)f.content_length-1;
  std::string range=std::to_string(before)+"-"+std::to_string(last);
  CURL*c=curl_take();if(!c){error="curl init";return false;}
#ifndef VI_YTM_HOST
  console_curl_setup(c);
#endif
  Transfer t{&song,&generation,expected};curl_easy_setopt(c,CURLOPT_URL,url.c_str());curl_easy_setopt(c,CURLOPT_RANGE,range.c_str());curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(c,CURLOPT_MAXREDIRS,3L);curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,8L);curl_easy_setopt(c,CURLOPT_TIMEOUT,30L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,1024L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,10L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,collect);curl_easy_setopt(c,CURLOPT_WRITEDATA,&t);curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(c,CURLOPT_XFERINFODATA,&t);
  rc=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);curl_give(c);
  if(rc!=CURLE_OK||status<200||status>=300)break;
  if(status==200){complete=before==0;break;}
  if(song.bytes.size()==before)break;
  if(f.content_length<=0&&song.bytes.size()-before<chunk){complete=true;break;}
 }
 yt::log::line("audio client=%s itag=%d http=%ld bytes=%zu complete=%d result=%d",v.client.c_str(),f.itag,status,song.bytes.size(),complete,(int)rc);
 if(complete&&rc==CURLE_OK&&!song.bytes.empty())return true;
 song.retry=retry_for(rc!=CURLE_OK&&rc!=CURLE_WRITE_ERROR&&rc!=CURLE_ABORTED_BY_CALLBACK,status);   /* those two: too large, or skipped */
 error="YouTube audio HTTP "+std::to_string(status)+" / "+curl_easy_strerror(rc);return false;
}
static std::vector<yt::Format> pick_formats(const yt::VideoInfo &v){
 std::vector<yt::Format> audio;
 for(auto&f:v.formats)if(yt::is_audio_codec(f.codec)&&f.content_length<=(long long)kSongMax)audio.push_back(f);
 std::sort(audio.begin(),audio.end(),[](const auto&a,const auto&b){
  bool ag=a.content_length<=(long long)kSongGood,bg=b.content_length<=(long long)kSongGood;
  if(ag!=bg)return ag;                                       /* the ones that fit in 48 MB first, best bitrate first */
  return ag?a.bitrate>b.bitrate:a.content_length<b.content_length;});   /* then the smallest of the big ones */
 return audio;
}
Song source_song(const Track &track,const std::atomic<unsigned> &generation,unsigned expected){
 Song song;song.track=track;std::string error;
 for(int pass=0;pass<3;pass++){
  if(generation.load()!=expected)return song;
  yt::InnerTube y;y.set_timeout(8);y.set_stop([&]{return generation.load()!=expected;});std::vector<yt::VideoInfo> variants;std::string perr;
  if(pass==0)y.set_first_answer(true);
  if(pass==2){std::string token=account_token();bool age=error.find("age")!=std::string::npos||error.find("edad")!=std::string::npos||error.find("Sign in")!=std::string::npos;
   if(token.empty()||!age)break;y.set_access_token(token);yt::log::line("song: trying through the account (%s)",error.c_str());}
  if(!y.player_variants(track.id,&variants,&perr)){error=perr;song.retry=y.trouble()==2?kNoConnection:y.trouble()?kTrouble:0;if(y.trouble()==2)break;continue;}
  for(auto&v:variants){if(generation.load()!=expected)return song;
   yt::Descrambler decipher;
   for(auto&f:pick_formats(v)){if(generation.load()!=expected)return song;std::string url=f.url;
    if(f.ciphered){if(!decipher.ready()&&!decipher.prepare(v.player_js_url,&error))continue;url=decipher.descramble(f.cipher_url,f.cipher_s,f.cipher_sp,&error);if(url.empty())continue;}
    long status=0;
    if(f.content_length>kStreamFrom?stream_format(song,url,f,v,track,status,error):fetch_format(song,url,f,v,track,generation,expected,status,error)){if(!v.title.empty())song.track.title=v.title;if(song.track.artist.empty())song.track.artist=artist_name(v.author);song.length_s=v.length_s;song.retry=0;return song;}
    if(status==403)break;                                    /* this answer's links are refused: the next answer / pass */
   }
  }
 }
 song.bytes.clear();song.bytes.shrink_to_fit();song.remote.reset();song.error=error.empty()?L("YouTube hat kein abspielbares Audio geliefert","YouTube offered no playable audio"):error;return song;
}
std::vector<Track> source_related(const std::string &id,bool long_form){
 std::vector<Track> out;yt::InnerTube y;y.set_timeout(8);yt::FeedPage fp;
 if(!y.related(id,&fp)){yt::log::line("related: %s",fp.error.c_str());return out;}
 std::set<std::string> seen{id};
 for(auto&it:fp.items){if(it.video_id.size()!=11||it.live||it.length_s>6*3600||!seen.insert(it.video_id).second)continue;
  if(long_form?it.length_s<20*60:(it.length_s<60||it.length_s>12*60))continue;
  if(long_form){std::string lt=it.title;for(auto&ch:lt)ch=(char)tolower((unsigned char)ch);   /* other stations, not long video essays */
   if(lt.find("radio")==std::string::npos&&lt.find(" fm")==std::string::npos)continue;}
  out.push_back({it.video_id,it.title,artist_name(it.author)});if(out.size()>=25)break;}
 yt::log::line("related: %zu songs",out.size());return out;
}
bool source_like(const std::string &id,std::string &error){
 std::string token=account_token();if(token.empty()){error=L("Melde dich bei YouTube an, um Songs zu liken","Connect your YouTube account to use Like");return false;}
 yt::InnerTube y;y.set_timeout(8);y.set_access_token(token);std::string why;if(y.like(id,&why))return true;
 yt::log::line("like refused: %s",why.c_str());error=L("YouTube hat das abgelehnt (falls es so bleibt: neu anmelden)","YouTube refused it (if it keeps happening, connect your account again)");return false;
}
