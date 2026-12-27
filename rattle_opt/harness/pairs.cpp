#include <bimg/bimg.h>
#include <map>
#include <vector>
#include <cstdio>
int main(){
 std::map<std::pair<int,float>,std::pair<int,int>> states;
 for(int a=0;a<256;a++)for(int b=0;b<256;b++)states[{a+b,a*(1.f/255)+b*(1.f/255)}]={a,b};
 int n=states.size(),w=2*n;
 std::vector<unsigned char> src(w*w*4),dst(n*n*4),expected(dst);
 int i=0;
 for(auto [ka,a]:states)for(auto [kb,b]:states){
  int p=4*(2*(i/n)*w+2*(i%n));
  for(int c=0;c<4;c++){
   src[p+c]=a.first;src[p+4+c]=a.second;src[p+w*4+c]=b.first;src[p+w*4+4+c]=b.second;
   expected[i*4+c]=(ka.first+kb.first+2)/4;
  }i++;
 }
 bimg::imageRgba8Downsample2x2(dst.data(),w,w,1,w*4,n*4,src.data(),false);
 size_t errors=0;for(size_t j=0;j<dst.size();j++)errors+=expected[j]!=dst[j];
 printf("states %d combinations %d channels %zu differences %zu\n",n,i,dst.size(),errors);
 return errors!=0;
}
