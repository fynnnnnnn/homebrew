// YouTube account: Google's device flow for TV clients (vendor/yt/yt/auth.cpp, from youtube-tv) and our own small reader
// for the TV client's answers. The TV client is the only one YouTube serves with a third-party OAuth token; its pages are
// tvBrowseRenderer trees of tileRenderer objects, read here by walking the tree (no fixed path, so layout changes around
// the tiles do not break it).
#include "account.h"
#include "lang.h"
#include "yt/auth.hpp"
#include "yt/http.hpp"
#include "yt/log.hpp"
#include "third_party/yyjson/yyjson.h"
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

namespace {
constexpr const char *kBrowse="https://www.youtube.com/youtubei/v1/browse?prettyPrint=false";
constexpr const char *kTvUa="Mozilla/5.0 (ChromiumStylePlatform) Cobalt/25.lts.30.1034943-gold (unlike Gecko), Unknown_TV_Unknown_0/Unknown (Unknown, Unknown)";
constexpr const char *kWebUa="Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/138.0.0.0 Safari/537.36";
std::mutex am;                      // the Auth object and the access token (network calls run under it)
std::mutex m;                       // the visible state below (never held across a network call)
std::unique_ptr<yt::Auth> auth;bool in=false;
std::string bearer;std::chrono::steady_clock::time_point access_t;
Said state;std::string code,url,error;unsigned flow=0;   // flow: generation of the running device flow

std::string esc(const std::string &s){std::string o;for(unsigned char c:s){if(c=='"'||c=='\\'){o+='\\';o+=(char)c;}else if(c<32){char b[8];snprintf(b,sizeof b,"\\u%04x",c);o+=b;}else o+=(char)c;}return o;}
std::string text(yyjson_val *v){
 if(!v)return {};const char *s=yyjson_get_str(yyjson_obj_get(v,"simpleText"));if(s)return s;
 std::string o;yyjson_val *runs=yyjson_obj_get(v,"runs");size_t i,n;yyjson_val *r;yyjson_arr_foreach(runs,i,n,r){const char *t=yyjson_get_str(yyjson_obj_get(r,"text"));if(t)o+=t;}return o;
}
yyjson_val *path(yyjson_val *v,std::initializer_list<const char*> keys){for(const char *k:keys){if(!v)return nullptr;v=yyjson_obj_get(v,k);}return v;}
// every object stored under key `name` anywhere in the tree, in document order
void collect(yyjson_val *v,const char *name,std::vector<yyjson_val*> &out){
 if(yyjson_is_obj(v)){size_t i,n;yyjson_val *k,*x;yyjson_obj_foreach(v,i,n,k,x){if(!strcmp(yyjson_get_str(k),name)&&yyjson_is_obj(x))out.push_back(x);collect(x,name,out);}}
 else if(yyjson_is_arr(v)){size_t i,n;yyjson_val *x;yyjson_arr_foreach(v,i,n,x)collect(x,name,out);}
}
std::string first_continuation(yyjson_val *root){
 std::vector<yyjson_val*> c;collect(root,"nextContinuationData",c);
 for(auto *x:c){const char *t=yyjson_get_str(yyjson_obj_get(x,"continuation"));if(t&&*t)return t;}
 c.clear();collect(root,"continuationCommand",c);
 for(auto *x:c){const char *t=yyjson_get_str(yyjson_obj_get(x,"token"));if(t&&*t)return t;}
 return {};
}
yt::http::Response tv_browse(const std::string &token,const std::string &field,const std::string &value){
 std::string body="{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"7.20260707.07.00\",\"hl\":\""+std::string(ui_code())+"\","
                  "\"deviceMake\":\"Sony\",\"deviceModel\":\"PS5\"}},\""+field+"\":\""+esc(value)+"\"}";
 return yt::http::post_json(kBrowse,{{"Content-Type","application/json"},{"User-Agent",kTvUa},{"Authorization","Bearer "+token}},body,15);
}
yt::http::Response tv_next(const std::string &token,const std::string &playlist,const std::string &params){
 std::string body="{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"7.20260707.07.00\",\"hl\":\""+std::string(ui_code())+"\","
                  "\"deviceMake\":\"Sony\",\"deviceModel\":\"PS5\"}},\"playlistId\":\""+esc(playlist)+"\""+(params.empty()?"":",\"params\":\""+esc(params)+"\"")+"}";
 return yt::http::post_json("https://www.youtube.com/youtubei/v1/next?prettyPrint=false",
                            {{"Content-Type","application/json"},{"User-Agent",kTvUa},{"Authorization","Bearer "+token}},body,15);
}
Track tile_track(yyjson_val *t){
 const char *v=yyjson_get_str(path(t,{"onSelectCommand","watchEndpoint","videoId"}));if(!v||strlen(v)!=11)return {};
 yyjson_val *md=path(t,{"metadata","tileMetadataRenderer"});Track tr{v,text(yyjson_obj_get(md,"title")),{}};
 yyjson_val *l0=yyjson_arr_get_first(yyjson_obj_get(md,"lines"));yyjson_val *it=yyjson_arr_get_first(path(l0,{"lineRenderer","items"}));tr.artist=text(path(it,{"lineItemRenderer","text"}));
 std::vector<yyjson_val*> ov;collect(yyjson_obj_get(t,"header"),"thumbnailOverlayTimeStatusRenderer",ov);if(!ov.empty()){tr.length=text(yyjson_obj_get(ov[0],"text"));if(tr.length.find(':')==std::string::npos)tr.length.clear();}
 if(tr.title.empty())tr.title=tr.id;return tr;
}
// a mix ("RD..." seeded by a song): no playlist page, only the watch queue (/next), one batch of songs
bool mix_queue(const std::string &token,const std::string &id,std::vector<Track> &tracks){
 for(const char *params:{"wAEB",""}){
  auto r=tv_next(token,id,params);if(!r.http_ok())continue;
  yyjson_doc *d=yyjson_read(r.body.data(),r.body.size(),0);if(!d)continue;
  std::vector<yyjson_val*> w;collect(yyjson_doc_get_root(d),"playlistPanelVideoWrapperRenderer",w);std::set<std::string> seen;
  for(auto *x:w){Track t=tile_track(path(x,{"primaryRenderer","tileRenderer"}));if(!t.id.empty()&&seen.insert(t.id).second)tracks.push_back(t);}
  yyjson_doc_free(d);if(!tracks.empty())return true;
 }
 return false;
}
std::string strip_vl(std::string id){if(id.rfind("VL",0)==0)id.erase(0,2);return id;}
void tiles_to_playlists(yyjson_val *root,std::vector<AccountPlaylist> &out,std::set<std::string> &seen){
 std::vector<yyjson_val*> tiles;collect(root,"tileRenderer",tiles);
 for(auto *t:tiles){
  const char *type=yyjson_get_str(yyjson_obj_get(t,"contentType"));if(!type||strcmp(type,"TILE_CONTENT_TYPE_PLAYLIST"))continue;
  std::string id;const char *b=yyjson_get_str(path(t,{"onSelectCommand","browseEndpoint","browseId"}));
  if(b)id=strip_vl(b);else{const char *p=yyjson_get_str(path(t,{"onSelectCommand","watchPlaylistEndpoint","playlistId"}));if(p)id=p;}
  if(id.empty()||id=="WL"||!seen.insert(id).second)continue;
  AccountPlaylist p;p.id=id;yyjson_val *md=path(t,{"metadata","tileMetadataRenderer"});p.title=text(yyjson_obj_get(md,"title"));
  size_t i,n;yyjson_val *line;yyjson_arr_foreach(yyjson_obj_get(md,"lines"),i,n,line){size_t j,k;yyjson_val *it;yyjson_arr_foreach(path(line,{"lineRenderer","items"}),j,k,it){std::string s=text(path(it,{"lineItemRenderer","text"}));if(!s.empty()){if(!p.subtitle.empty())p.subtitle+=" · ";p.subtitle+=s;}}}
  yyjson_val *th=path(t,{"header","tileHeaderRenderer","thumbnail","thumbnails"});yyjson_val *f=yyjson_arr_get_first(th);const char *u=yyjson_get_str(yyjson_obj_get(f,"url"));if(u)p.thumb=u;
  if(!p.title.empty())out.push_back(p);
 }
}
} // namespace

void account_init(const std::string &token_path){std::lock_guard<std::mutex> a(am);std::lock_guard<std::mutex> l(m);auth=std::make_unique<yt::Auth>(token_path);in=auth->signed_in();state=in?Said{"Angemeldet","Signed in"}:Said{"Nicht angemeldet","Signed out"};}
std::string account_json(){

 std::lock_guard<std::mutex> l(m);
 return "{\"signed_in\":"+std::string(in?"true":"false")+",\"state\":\""+esc(state.text())+"\",\"code\":\""+esc(code)+"\",\"url\":\""+esc(url)+"\",\"error\":\""+esc(error)+"\"}";
}
bool account_failed(){std::lock_guard<std::mutex> l(m);return !in&&code.empty()&&!error.empty();}
void account_login(){
 unsigned mine;{std::lock_guard<std::mutex> l(m);mine=++flow;code.clear();url.clear();error.clear();state=Said{"Code wird bei Google angefordert","Asking Google for a code"};}
 std::thread([mine]{
  yt::DeviceCode dc;{std::lock_guard<std::mutex> a(am);if(!auth)return;dc=auth->begin();}
  {std::lock_guard<std::mutex> l(m);if(flow!=mine)return;
   if(!dc.ok()){error=dc.error;state=Said{"Kein Code von Google erhalten","Could not get a code"};return;}code=dc.user_code;url=dc.verification_url;state=Said{"Code eingeben","Enter the code"};}
  for(int i=0;i<200;i++){
   std::this_thread::sleep_for(std::chrono::seconds(dc.interval_s>0?dc.interval_s:5));
   {std::lock_guard<std::mutex> l(m);if(flow!=mine)return;}
   std::string err;yt::Poll p;{std::lock_guard<std::mutex> a(am);p=auth->poll(dc,&err);if(p==yt::Poll::done){bearer=auth->access_token();access_t=std::chrono::steady_clock::now();}}
   std::lock_guard<std::mutex> l(m);if(flow!=mine)return;
   if(p==yt::Poll::slow_down)dc.interval_s+=5;
   else if(p==yt::Poll::done){in=true;code.clear();url.clear();state=Said{"Angemeldet","Signed in"};yt::log::line("account: signed in");return;}
   else if(p==yt::Poll::denied){code.clear();state=Said{"Zugriff verweigert","Access denied"};return;}
   else if(p==yt::Poll::expired){code.clear();state=Said{"Der Code ist abgelaufen: fordere einen neuen an","The code expired: ask for a new one"};return;}
   else if(p==yt::Poll::failed){code.clear();error=err;state=Said{"Anmeldung fehlgeschlagen","Could not sign in"};return;}
  }
  std::lock_guard<std::mutex> l(m);if(flow==mine){code.clear();state=Said{"Der Code ist abgelaufen: fordere einen neuen an","The code expired: ask for a new one"};}
 }).detach();
}
// forgets the account on the console only: no revoke at Google, because the grant belongs to the "YouTube on TV" client
// and revoking it could also sign the user's TVs out
void account_logout(){
 {std::lock_guard<std::mutex> a(am);if(auth)auth->sign_out();bearer.clear();}
 {std::lock_guard<std::mutex> l(m);flow++;in=false;code.clear();url.clear();error.clear();state=Said{"Nicht angemeldet","Signed out"};}
 yt::log::line("account: signed out on the console");
}
std::string account_token(){
 std::lock_guard<std::mutex> a(am);if(!auth||!auth->signed_in())return {};
 if(!bearer.empty()&&std::chrono::steady_clock::now()-access_t<std::chrono::minutes(45))return bearer;
 std::string err;bool ok=auth->refresh(&err),still=auth->signed_in();
 if(ok){bearer=auth->access_token();access_t=std::chrono::steady_clock::now();}else bearer.clear();
 std::lock_guard<std::mutex> l(m);in=still;
 if(!ok){error=err;state=still?Said{"Die Sitzung konnte nicht erneuert werden","Could not renew the session"}:Said{"Die Sitzung ist abgelaufen: bitte neu anmelden","The session expired: sign in again"};yt::log::line("account: refresh failed: %s",err.c_str());return {};}
 error.clear();state=Said{"Angemeldet","Signed in"};return bearer;
}
std::string account_browse(const std::string &field,const std::string &value){
 std::string token=account_token();if(token.empty())return {};
 auto r=tv_browse(token,field,value);yt::log::line("account browse%s: http %ld, %zu bytes",field=="browseId"?"":" (more)",(long)r.status,r.body.size());return r.http_ok()?r.body:std::string();
}
bool account_add_to_playlist(const std::string &playlist,const std::string &video,std::string &err){
 std::string token=account_token();if(token.empty()){err=L("Melde dich zuerst bei YouTube an","Sign in to YouTube first");return false;}
 std::string body="{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"7.20260707.07.00\",\"hl\":\""+std::string(ui_code())+"\",\"deviceMake\":\"Sony\",\"deviceModel\":\"PS5\"}},"
                  "\"playlistId\":\""+esc(strip_vl(playlist))+"\",\"actions\":[{\"action\":\"ACTION_ADD_VIDEO\",\"addedVideoId\":\""+esc(video)+"\",\"dedupeOption\":\"DEDUPE_OPTION_CHECK\"}]}";
 auto r=yt::http::post_json("https://www.youtube.com/youtubei/v1/browse/edit_playlist?prettyPrint=false",{{"Content-Type","application/json"},{"User-Agent",kTvUa},{"Authorization","Bearer "+token}},body,15);
 std::string status;yyjson_doc *d=yyjson_read(r.body.data(),r.body.size(),0);if(d){const char *s=yyjson_get_str(yyjson_obj_get(yyjson_doc_get_root(d),"status"));if(s)status=s;yyjson_doc_free(d);}
 yt::log::line("add to playlist: http %ld %s",(long)r.status,status.c_str());
 if(r.http_ok()&&status=="STATUS_SUCCEEDED")return true;
 err=r.http_ok()?L("Der Song ist schon in dieser Playlist","The song is already in this playlist"):std::string(L("YouTube hat das abgelehnt","YouTube refused it"))+" ("+std::to_string(r.status)+")";return false;
}
std::vector<AccountPlaylist> account_playlists(std::string &err){
 std::vector<AccountPlaylist> out;std::set<std::string> seen;std::string token=account_token();
 if(token.empty()){err=L("Nicht angemeldet","Signed out");return out;}
 // YouTube Music's own list only: FEplaylist_aggregation would add the video playlists saved on YouTube
 for(const char *id:{"FEmusic_liked_playlists"}){
  auto r=tv_browse(token,"browseId",id);
  if(!r.http_ok()){if(out.empty())err=std::string(L("YouTube antwortete ","YouTube answered "))+std::to_string(r.status)+(r.error.empty()?"":" ("+r.error+")");continue;}
  yyjson_doc *d=yyjson_read(r.body.data(),r.body.size(),0);if(!d)continue;tiles_to_playlists(yyjson_doc_get_root(d),out,seen);yyjson_doc_free(d);
 }
 if(!out.empty())err.clear();return out;
}
bool account_playlist(const std::string &token,const std::string &id,std::string &name,std::string &err,const std::function<bool(const std::vector<Track>&)> &page){
 std::vector<Track> tracks;std::set<std::string> seen,conts;std::string cont;
 for(int i=0;i<120&&tracks.size()<1500;i++){
  auto r=cont.empty()?tv_browse(token,"browseId","VL"+id):tv_browse(token,"continuation",cont);
  if(!r.http_ok()){if(i==0){if(id.rfind("RD",0)==0&&mix_queue(token,id,tracks)){page(tracks);return true;}
    err=std::string(L("YouTube antwortete ","YouTube answered "))+std::to_string(r.status)+(r.error.empty()?"":" ("+r.error+")");return false;}break;}
  yyjson_doc *d=yyjson_read(r.body.data(),r.body.size(),0);if(!d){if(i==0){err=L("Ungültige Antwort von YouTube","Invalid answer from YouTube");return false;}break;}
  yyjson_val *root=yyjson_doc_get_root(d);
  if(i==0){std::vector<yyjson_val*> md;collect(root,"entityMetadataRenderer",md);if(!md.empty())name=text(yyjson_obj_get(md[0],"title"));}
  std::vector<yyjson_val*> tiles;collect(root,"tileRenderer",tiles);size_t before=tracks.size();
  for(auto *t:tiles){
   Track tr=tile_track(t);if(tr.id.empty()||!seen.insert(tr.id).second)continue;tracks.push_back(tr);
  }
  cont=first_continuation(root);yyjson_doc_free(d);
  if(i==0&&tracks.empty()){err=L("Die Playlist ist leer oder YouTube hat sie nicht geliefert","The playlist is empty or YouTube did not return it");return false;}
  if(tracks.size()>before&&!page(tracks))return true;
  if(cont.empty()||!conts.insert(cont).second)break;
 }
 return true;
}
std::string public_playlist_name(const std::string &id){
 std::string body="{\"context\":{\"client\":{\"clientName\":\"WEB\",\"clientVersion\":\"2.20260114.08.00\",\"hl\":\""+std::string(ui_code())+"\"}},\"browseId\":\"VL"+esc(id)+"\"}";
 auto r=yt::http::post_json(kBrowse,{{"Content-Type","application/json"},{"User-Agent",kWebUa}},body,10);
 if(!r.http_ok())return {};
 yyjson_doc *d=yyjson_read(r.body.data(),r.body.size(),0);if(!d)return {};
 std::string name;yyjson_val *root=yyjson_doc_get_root(d);
 const char *t=yyjson_get_str(path(root,{"metadata","playlistMetadataRenderer","title"}));if(t)name=t;
 if(name.empty()){t=yyjson_get_str(path(root,{"microformat","microformatDataRenderer","title"}));if(t)name=t;}
 yyjson_doc_free(d);return name;
}
/* vi-ytm 2.0: podcasts. YouTube Music opens a podcast as the page MPSP<playlist id>; it answers only for podcasts (a
   music playlist gets an error), with the podcast's name and its square cover. Read anonymously (WEB_REMIX). */
namespace {
constexpr const char *kRemixBrowse="https://music.youtube.com/youtubei/v1/browse?prettyPrint=false";
constexpr const char *kRemixSearch="https://music.youtube.com/youtubei/v1/search?prettyPrint=false";
std::string remix_body(const std::string &tail){return "{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20260114.01.00\",\"hl\":\""+std::string(ui_code())+"\"}},"+tail+"}";}
yt::http::Response remix_post(const char *url,const std::string &tail){return yt::http::post_json(url,{{"Content-Type","application/json"},{"User-Agent",kWebUa},{"Origin","https://music.youtube.com"},{"Referer","https://music.youtube.com/"}},remix_body(tail),10);}
std::string biggest(yyjson_val *thumbs){std::string url;long best=-1;size_t i,n;yyjson_val *x;yyjson_arr_foreach(thumbs,i,n,x){const char *u=yyjson_get_str(yyjson_obj_get(x,"url"));long w=(long)yyjson_get_num(yyjson_obj_get(x,"width"));if(u&&w>best){best=w;url=u;}}
 if(url.rfind("//",0)==0)url="https:"+url;return url.rfind("https://",0)==0?url:std::string();}
}
bool podcast_info(const std::string &id,std::string &name,std::string &cover){
 name.clear();cover.clear();if(id.empty()||id.size()>160)return false;
 auto r=remix_post(kRemixBrowse,"\"browseId\":\"MPSP"+esc(id)+"\"");if(!r.http_ok())return false;
 yyjson_doc *d=yyjson_read(r.body.data(),r.body.size(),0);if(!d)return false;yyjson_val *root=yyjson_doc_get_root(d);
 if(!yyjson_obj_get(root,"error")){yyjson_val *mf=path(root,{"microformat","microformatDataRenderer"});
  cover=biggest(path(mf,{"thumbnail","thumbnails"}));const char *t=yyjson_get_str(yyjson_obj_get(mf,"title"));if(t)name=t;
  if(cover.empty()||name.empty()){std::vector<yyjson_val*> h;collect(root,"musicResponsiveHeaderRenderer",h);
   if(!h.empty()){if(name.empty())name=text(yyjson_obj_get(h[0],"title"));if(cover.empty())cover=biggest(path(h[0],{"thumbnail","musicThumbnailRenderer","thumbnail","thumbnails"}));}}}
 yyjson_doc_free(d);return !cover.empty()||!name.empty();
}
std::vector<Found> podcast_search(const std::string &q,std::string &error){
 std::vector<Found> out;error.clear();
 /* the "Podcasts" filter of YouTube Music search */
 auto r=remix_post(kRemixSearch,"\"query\":\""+esc(q)+"\",\"params\":\"EgWKAQJQAWoKEAMQBBAJEAoQBQ%3D%3D\"");
 if(!r.http_ok()){error=std::string(L("YouTube antwortete ","YouTube answered "))+std::to_string(r.status);return out;}
 yyjson_doc *d=yyjson_read(r.body.data(),r.body.size(),0);if(!d){error=L("Ungültige Antwort von YouTube","Invalid answer from YouTube");return out;}
 std::vector<yyjson_val*> items;collect(yyjson_doc_get_root(d),"musicResponsiveListItemRenderer",items);std::set<std::string> seen;
 for(auto *it:items){const char *b=yyjson_get_str(path(it,{"navigationEndpoint","browseEndpoint","browseId"}));if(!b||strncmp(b,"MPSP",4))continue;
  std::string id=b+4;if(id.empty()||!seen.insert(id).second)continue;
  yyjson_val *cols=yyjson_obj_get(it,"flexColumns");std::string title=text(path(yyjson_arr_get(cols,0),{"musicResponsiveListItemFlexColumnRenderer","text"}));
  std::string by=text(path(yyjson_arr_get(cols,1),{"musicResponsiveListItemFlexColumnRenderer","text"}));
  out.push_back({id,title,by,biggest(path(it,{"thumbnail","musicThumbnailRenderer","thumbnail","thumbnails"}))});if(out.size()>=20)break;}
 yyjson_doc_free(d);if(out.empty())error=L("Keine Treffer","No results");
 yt::log::line("podcast search: %zu podcasts",out.size());return out;
}
