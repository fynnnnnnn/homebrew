// vi-ytm 2.1: netcheck.h. Lookups go through the system resolver (console: console_curl_resolve, IPv4, up to ~10 s for
// a name that does not answer; PC tests: getaddrinfo), all at once on their own threads.
#include "netcheck.h"
#include <cstdint>
#include <future>
#ifdef VI_YTM_HOST
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#else
#include "console_curl.h"
#endif

bool net_sinkhole(unsigned a){
 unsigned b0=a>>24,b1=(a>>16)&255;
 return b0==0||b0==127||b0==10||(b0==172&&b1>=16&&b1<=31)||(b0==192&&b1==168)||(b0==169&&b1==254);
}
namespace {
enum Res{good,bad,none};   // resolves to a public address / to a sinkhole / not at all
uint32_t host_order(uint32_t net){const unsigned char *b=(const unsigned char*)&net;return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];}
Res lookup(const std::string &host){
#ifndef VI_YTM_HOST
 uint32_t a=0;if(console_curl_resolve(host.c_str(),&a)!=0)return none;return net_sinkhole(host_order(a))?bad:good;   // the console's resolver gives one address
#else
 addrinfo hints{};hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;addrinfo *r=nullptr;
 if(getaddrinfo(host.c_str(),"443",&hints,&r)!=0||!r)return none;
 Res out=bad;for(addrinfo *p=r;p;p=p->ai_next)if(p->ai_family==AF_INET&&!net_sinkhole(host_order(((sockaddr_in*)p->ai_addr)->sin_addr.s_addr)))out=good;
 freeaddrinfo(r);return out;
#endif
}
} // namespace

NetCheck net_check_hosts(const std::vector<std::pair<std::string,std::string>> &hosts,const std::vector<std::string> &control){
 std::vector<std::future<Res>> h,c;
 for(auto &x:hosts)h.push_back(std::async(std::launch::async,lookup,x.first));
 for(auto &x:control)c.push_back(std::async(std::launch::async,lookup,x));
 NetCheck n;bool online=control.empty();
 for(auto &f:c)if(f.get()==good)online=true;
 int unresolved=0;
 for(size_t i=0;i<h.size();i++){Res r=h[i].get();if(r==good)continue;if(r==none)unresolved++;
  bool have=false;for(auto &d:n.blocked)if(d==hosts[i].second)have=true;if(!have)n.blocked.push_back(hosts[i].second);}
 if(n.blocked.empty())return n;
 // nothing resolves at all, not even the control names: no DNS / Internet (a block answers, an outage does not)
 n.kind=!online&&unresolved==(int)hosts.size()?NetCheck::offline:NetCheck::dns_blocked;
 if(n.kind==NetCheck::offline)n.blocked.clear();
 return n;
}
NetCheck net_check(){
 return net_check_hosts({{"www.youtube.com","youtube.com"},{"music.youtube.com","youtube.com"},{"youtubei.googleapis.com","googleapis.com"},{"oauth2.googleapis.com","googleapis.com"},
                         {"redirector.googlevideo.com","googlevideo.com"},{"i.ytimg.com","ytimg.com"},{"yt3.ggpht.com","ggpht.com"}},
                        {"www.cloudflare.com","www.wikipedia.org"});
}
