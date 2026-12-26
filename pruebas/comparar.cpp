// compara, archivo a archivo, lo que ve el juego: cmp <nuestro first> <romfs original> <romfs del mod a mano>
#include <memory>
#include <map>
#include "core/egs.h"
#include <cstdio>
#include <set>
struct S{ std::vector<std::unique_ptr<Package>> p; void add(std::string b){ if(!fileExists(b+".hed")) return; p.push_back(std::make_unique<Package>()); p.back()->open(b+".hed",b+".pkg"); }
 bool get(const Md5&m,std::string&o,int&nh){ for(auto&q:p) if(auto*e=q->find(m)){ Asset a=q->read(*e); Bytes b=a.original(); o=hex(md5(b.data(),b.size())); std::map<std::string,std::string> r; for(size_t i=0;i<a.rem.size();i++){ Bytes x=decodeBlob(q->readRem(a,i),a.rem[i].compressed,a.rem[i].decompressed,EgsKey(a.header)); r[a.rem[i].str()]+=fmt("%d:",a.rem[i].originalOffset)+hex(md5(x.data(),x.size())); } nh=r.size(); for(auto&k:r) o+="|"+k.first+k.second; return true;} return false; } };
int main(int,char**v){ S a,b; std::string R=v[2],M=v[3]; a.add(v[1]); for(auto n:{"second","third","fourth"}) a.add(R+"/bbs_"+n); b.add(M+"/bbs_first"); for(auto n:{"second","third","fourth"}) b.add(fileExists(M+"/bbs_"+n+".hed")?M+"/bbs_"+n:R+"/bbs_"+n);
 S o; for(auto n:{"first","second","third","fourth"}) o.add(R+"/bbs_"+n);
 std::set<Md5> k; for(auto&e:a.p[0]->entries) k.insert(e.name); for(auto&q:b.p) for(auto&e:q->entries){ const HedEntry*z=nullptr; for(auto&w:o.p) if((z=w->find(e.name))) break; if(!z||z->dataLength!=e.dataLength||z->offset!=e.offset) k.insert(e.name);} 
 int eq=0,df=0,fa=0,so=0; for(auto&m:k){ std::string x,y; int h1=0,h2=0; bool p=a.get(m,x,h1),q=b.get(m,y,h2); if(p&&q){ if(x==y) eq++; else { df++; if(df<6) printf(" distinto %s hd %d/%d igual archivo=%d\n",hex(m).c_str(),h1,h2,x.substr(0,32)==y.substr(0,32)); } } else if(q) fa++; else so++; }
 printf("comparados=%zu iguales=%d distintos=%d faltan=%d solo_en_el_de_github=%d\n",k.size(),eq,df,fa,so); }
