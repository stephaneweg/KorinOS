// metagame.cpp -- essai jetable pour docs/etude/TCG-TYCOON.md : un metagame nait-il de parties simulees ?
//     g++ -O2 -o /tmp/metagame tools/tcgtycoon/metagame.cpp && /tmp/metagame [graine] [force ajoutee a une carte]
#include <cstdio>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <cmath>
struct Rng{uint64_t s;uint32_t n(){s^=s<<13;s^=s>>7;s^=s<<17;return s>>32;}int i(int k){return n()%k;}float f(){return n()/4294967296.f;}};
enum{NONE,RUSH,GUARD,DRAIN,BURN,DRAW,BUFF,NK};const char*KN[]={"-","Ruée","Garde","Drain","Brûle","Pioche","Renfort"};
struct Card{int fac,cost,atk,hp,key,rar;};
std::vector<Card> C;using Deck=std::vector<int>;
struct U{int a,h,c;bool act;};struct P{int life=20,mana=0;std::vector<int>lib,hand;std::vector<U>b;};
long turns=0;
void draw(P&p){if(p.lib.empty()){p.life-=2;return;}if(p.hand.size()<8)p.hand.push_back(p.lib.back());p.lib.pop_back();}
int play(const Deck&x,const Deck&y,Rng&r){P p[2];p[0].lib=x;p[1].lib=y;for(auto&q:p){for(int i=q.lib.size()-1;i>0;i--)std::swap(q.lib[i],q.lib[r.i(i+1)]);for(int k=0;k<4;k++)draw(q);}draw(p[1]);
 for(int t=0;t<60;t++){turns++;P&m=p[t&1],&o=p[1-(t&1)];m.mana=std::min(8,t/2+1);draw(m);for(auto&u:m.b)u.act=true;
  for(;;){int bi=-1,bv=-1;for(size_t k=0;k<m.hand.size();k++){auto&c=C[m.hand[k]];if(c.cost<=m.mana&&c.cost*10+c.atk+c.key>bv&&m.b.size()<7)bv=c.cost*10+c.atk+c.key,bi=k;}if(bi<0)break;int id=m.hand[bi];auto c=C[id];m.hand.erase(m.hand.begin()+bi);m.mana-=c.cost;
   if(c.key==BURN){int d=1+c.cost/2;int b=-1;for(size_t k=0;k<o.b.size();k++)if(o.b[k].h<=d&&(b<0||o.b[k].a>o.b[b].a))b=k;if(b>=0)o.b.erase(o.b.begin()+b);else o.life-=d;}
   if(c.key==DRAW)draw(m);if(c.key==BUFF)for(auto&u:m.b)u.a++;m.b.push_back({c.atk,c.hp,id,c.key==RUSH});}
  for(size_t k=0;k<m.b.size();k++){auto&u=m.b[k];if(!u.act||u.a<=0)continue;int g=-1,best=-1,dmg=0;for(auto&q:m.b)if(q.act)dmg+=q.a;bool gu=false;for(size_t j=0;j<o.b.size();j++)if(C[o.b[j].c].key==GUARD){gu=true;if(g<0||o.b[j].h<=u.a)g=j;}
   if(!gu&&dmg<o.life)for(size_t j=0;j<o.b.size();j++){int v=(u.a>=o.b[j].h?o.b[j].a*2:0)-(o.b[j].a>=u.h?u.a*2:0);if(v>best&&v>1)best=v,g=j;}
   if(C[u.c].key==DRAIN)m.life+=u.a;u.act=false;if(g<0){o.life-=u.a;}else{o.b[g].h-=u.a;u.h-=o.b[g].a;if(o.b[g].h<=0)o.b.erase(o.b.begin()+g);if(u.h<=0){m.b.erase(m.b.begin()+k);k--;}}}
  if(o.life<=0)return t&1;if(m.life<=0)return 1-(t&1);}return p[0].life>=p[1].life?0:1;}
Deck rnd(int f,Rng&r){std::vector<int>ok;for(size_t i=0;i<C.size();i++)if(C[i].fac==f||C[i].fac==0)ok.push_back(i);Deck d;while(d.size()<30){int c=ok[r.i(ok.size())];if(std::count(d.begin(),d.end(),c)<3)d.push_back(c);}return d;}
int main(int n,char**a){int seed=n>1?atoi(a[1]):1;int op=n>2?atoi(a[2]):0;Rng r{88172645463325252ull+seed*7919ull};for(int i=0;i<20;i++)r.n();
 for(int f=0;f<5;f++)for(int k=0;k<(f?24:16);k++){Card c;c.fac=f;c.cost=1+k%7;int pts=c.cost*2+1;c.key=r.f()<.5?(f&&r.f()<.6?(f==1?RUSH:f==2?GUARD:f==3?DRAIN:DRAW):1+r.i(NK-1)):0;pts-=c.key?1+(c.key==BURN||c.key==DRAW||c.key==BUFF):0;pts+=r.f()<.18?1:0;pts=std::max(2,pts);c.atk=std::max(1,std::min(pts-1,(int)(pts*(.35f+.3f*r.f())+.5f)));c.hp=pts-c.atk;C.push_back(c);}
 int oc=20;if(op){C[oc].cost=2,C[oc].atk=2+op,C[oc].hp=2+op;}
 const int N=64;std::vector<Deck>pop;std::vector<int>fac;for(int i=0;i<N;i++){fac.push_back(1+i%4);pop.push_back(rnd(fac[i],r));}
 auto t0=std::chrono::steady_clock::now();long games=0;
 for(int w=0;w<=12;w++){std::vector<float>win(N),pl(N);long fw[5]={},fp[5]={};std::vector<int>cw(C.size()),cp(C.size());
  for(int g=0;g<N*30;g++){int i=r.i(N),j=r.i(N);if(i==j)continue;int v=play(pop[i],pop[j],r);games++;int W=v?j:i,L=v?i:j;win[W]++,pl[W]++,pl[L]++;fw[fac[W]]++,fp[fac[W]]++,fp[fac[L]]++;}
  for(int i=0;i<N;i++)for(size_t c=0;c<C.size();c++)if(std::count(pop[i].begin(),pop[i].end(),(int)c))cp[c]++;
  if(w%3==0){printf("semaine %2d : ",w);for(int f=1;f<5;f++){int q=std::count(fac.begin(),fac.end(),f);printf("F%d %2d%% (%2.0f%%)  ",f,q*100/N,fp[f]?100.*fw[f]/fp[f]:0);}int m=0;for(size_t c=0;c<C.size();c++)if(cp[c]>cp[m])m=c;int used=0;for(int k:cp)used+=k>=N/16;printf("carte n1 : #%d (%s %d/%d/%d) dans %d%% ; %d cartes jouees\n",m,KN[C[m].key],C[m].cost,C[m].atk,C[m].hp,cp[m]*100/N,used);if(op)printf("             carte trop forte dans %d%% des decks\n",cp[oc]*100/N);}
  std::vector<int>o(N);for(int i=0;i<N;i++)o[i]=i;std::sort(o.begin(),o.end(),[&](int x,int y){return win[x]/std::max(1.f,pl[x])>win[y]/std::max(1.f,pl[y]);});
  for(int k=0;k<N/4;k++){int L=o[N-1-k],W=o[r.i(N/4)];if(L%5<3){int b=-1;for(int z:o)if(fac[z]==fac[L]){b=z;break;}if(b>=0&&b!=L&&r.f()<.6)pop[L]=pop[b];else pop[L]=rnd(fac[L],r);}else if(r.f()<.6){pop[L]=pop[W],fac[L]=fac[W];}else{fac[L]=1+r.i(4);pop[L]=rnd(fac[L],r);}}
  for(int k=N/4;k<N;k++)for(int e=0;e<3;e++){Deck&d=pop[o[k]];Deck q=rnd(fac[o[k]],r);int c=q[0];if(r.f()<.7){int W=o[r.i(N/3)];if(fac[W]==fac[o[k]])c=pop[W][r.i(30)];}if(std::count(d.begin(),d.end(),c)<3)d[r.i(30)]=c;}}
 double s=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();printf("%ld parties, %.1f tours en moyenne, %.0f parties/s (avec l'evolution)\n",games,(double)turns/games,games/s);}
