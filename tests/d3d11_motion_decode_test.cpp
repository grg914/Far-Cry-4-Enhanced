#include "d3d11_frame.hpp"
#include <cmath>
#include <limits>
#include <cstring>
using namespace fc4;
static int checkCameraFallback(ID3D11Device* d,ID3D11DeviceContext* c,D3DFrameExecutor& e){
    constexpr UINT w=9,h=7;
    float depthValues[w*h];UINT16 input[w*h*2]{};
    for(auto& z:depthValues)z=.25f;
    input[2]=0x3400;input[3]=0xb800; // +.25, -.5; must pass unchanged
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.Format=DXGI_FORMAT_R32_FLOAT;
    D3D11_SUBRESOURCE_DATA data{depthValues,w*4,0};
    ComPtr<ID3D11Texture2D> depth,motion,out;ComPtr<ID3D11ShaderResourceView> ds,ms;
    if(FAILED(d->CreateTexture2D(&desc,&data,depth.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(depth.Get(),nullptr,ds.GetAddressOf())))return 20;
    desc.Format=DXGI_FORMAT_R16G16_FLOAT;data.pSysMem=input;data.SysMemPitch=w*4;
    if(FAILED(d->CreateTexture2D(&desc,&data,motion.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(motion.Get(),nullptr,ms.GetAddressOf()))||
       FAILED(createNormalizedMotion(d,w,h,out.GetAddressOf())))return 21;
    sl::float4x4 id{};for(unsigned i=0;i<4;++i)id[i]={float(i==0),float(i==1),float(i==2),float(i==3)};
    sl::float4x4 proj{};proj[0]={1,0,0,0};proj[1]={0,1,0,0};proj[2]={0,0,.01f,-1};proj[3]={0,0,.1f,0};
    DuniaCameraMotion proof{};proof.camera={proj,id,proj,id};
    proof.camera.previousViewToClip[0].x=1.25f;
    proof.camera.previousViewToClip[1].y=1.25f;
    proof.rasterJitter={.375f,-.25f};proof.frame=proof.depthFrame=proof.motionFrame=7;
    proof.routeVerified=proof.rasterVerified=proof.objectMotionVerified=proof.depthVerified=proof.denseValid=proof.safeBoundary=true;
    sl::Constants constants{};if(!cameraMatrices(proof.camera,constants))return 22;
    for(unsigned i=0;i<4;++i){auto q=constants.clipToPrevClip[i];proof.nativeMatrixColumnMajor[i]=q.x;
        proof.nativeMatrixColumnMajor[4+i]=q.y;proof.nativeMatrixColumnMajor[8+i]=q.z;proof.nativeMatrixColumnMajor[12+i]=q.w;}
    auto invalid=proof;invalid.motionFrame--;if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),invalid)))return 23;
    invalid=proof;invalid.nativeMatrixColumnMajor[0]+=1;if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),invalid)))return 24;
    invalid=proof;invalid.rasterVerified=false;if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),invalid)))return 25;
    // All-zero identities used to pass equality without identifying a
    // native frame. Reject even with otherwise valid numeric witnesses.
    invalid=proof;invalid.frame=invalid.depthFrame=invalid.motionFrame=0;
    if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),invalid)))return 54;
    auto* bound=ms.Get();c->PSSetShaderResources(6,1,&bound);
    if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),proof)!=S_OK)return 26;
    ComPtr<ID3D11ShaderResourceView> check;c->PSGetShaderResources(6,1,check.GetAddressOf());
    if(check.Get()!=ms.Get())return 27;
    out->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;if(FAILED(d->CreateTexture2D(&desc,nullptr,read.GetAddressOf())))return 28;
    c->CopyResource(read.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 29;
    bool ok=true;
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        float v[2];std::memcpy(v,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*8,8);
        const float u=(x+.5f-proof.rasterJitter.x)/w,t=(y+.5f-proof.rasterJitter.y)/h;
        float ex=.25f*(u-.5f),ey=.25f*(t-.5f);
        if(x==1&&y==0){ex=.25f;ey=-.5f;}
        ok=ok&&std::abs(v[0]-ex)<1e-5f&&std::abs(v[1]-ey)<1e-5f;
    }
    c->Unmap(read.Get(),0);bound=nullptr;c->PSSetShaderResources(6,1,&bound);
    if(!ok)return 30;
    auto cameraOnly=proof;cameraOnly.cameraOnly=true;cameraOnly.objectMotionVerified=false;
    if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),cameraOnly)!=S_OK)return 60;
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 61;
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        float v[2];std::memcpy(v,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*8,8);
        const float u=(x+.5f-proof.rasterJitter.x)/w,t=(y+.5f-proof.rasterJitter.y)/h;
        ok=ok&&std::abs(v[0]-.25f*(u-.5f))<1e-5f&&std::abs(v[1]-.25f*(t-.5f))<1e-5f;
    }
    c->Unmap(read.Get(),0);if(!ok)return 62;
    cameraOnly.objectMotionVerified=true;
    if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),cameraOnly)))return 63;
    // The private SDK path stores the same result in native FP16; verify
    // camera fallback as well as exact passthrough of native object vectors.
    out->GetDesc(&desc);desc.Format=DXGI_FORMAT_R16G16_FLOAT;
    ComPtr<ID3D11Texture2D> half,halfRead;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,half.GetAddressOf())))return 31;
    if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),half.Get(),proof)!=S_OK)return 32;
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,halfRead.GetAddressOf())))return 33;
    c->CopyResource(halfRead.Get(),half.Get());
    if(FAILED(c->Map(halfRead.Get(),0,D3D11_MAP_READ,0,&map)))return 34;
    auto fromHalf=[](UINT16 h) noexcept {
        const unsigned exp=(h>>10)&31,mantissa=h&1023;
        if(exp==31)return std::numeric_limits<float>::quiet_NaN();
        const float v=exp?std::ldexp(1.f+mantissa/1024.f,int(exp)-15):std::ldexp(float(mantissa),-24);
        return h&0x8000?-v:v;
    };
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        UINT16 bits[2]{};std::memcpy(bits,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4,4);
        const float u=(x+.5f-proof.rasterJitter.x)/w,t=(y+.5f-proof.rasterJitter.y)/h;
        if(x==1&&y==0)ok=ok&&bits[0]==0x3400&&bits[1]==0xb800;
        else ok=ok&&std::abs(fromHalf(bits[0])-.25f*(u-.5f))<.0001f&&std::abs(fromHalf(bits[1])-.25f*(t-.5f))<.0001f;
    }
    c->Unmap(halfRead.Get(),0);if(!ok)return 35;
    // Current viewport shift affects only the nonzero incoming object branch.
    // Pick exactly representable raw FP16 offsets on a non-square extent:
    // (-1/32,+1/32) cancels (+w/32,-h/32) pixels, and vice versa.
    // A resulting zero object vector must NOT enter the camera fallback.
    auto shifted=proof;
    shifted.objectConvention=DuniaObjectMotionConvention::currentViewportShifted;
    if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),shifted)))return 36;
    shifted.zeroSentinelPreserved=true;
    auto unknown=shifted;unknown.objectConvention=static_cast<DuniaObjectMotionConvention>(99);
    if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),unknown)))return 37;
    for(int sign:{1,-1}){
        shifted.rasterJitter={sign*float(w)/32.f,-sign*float(h)/32.f};
        input[4]=sign==1?0xa800:0x2800;input[5]=sign==1?0x2800:0xa800;
        c->UpdateSubresource(motion.Get(),0,nullptr,input,w*4,0);
        if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),shifted)!=S_OK)return 38;
        c->CopyResource(read.Get(),out.Get());
        if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 39;
        for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
            float v[2];std::memcpy(v,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*8,8);
            const float u=(x+.5f-shifted.rasterJitter.x)/w,t=(y+.5f-shifted.rasterJitter.y)/h;
            float ex=.25f*(u-.5f),ey=.25f*(t-.5f);
            if(x==1&&y==0){ex=.25f+sign/32.f;ey=-.5f-sign/32.f;}
            if(x==2&&y==0){ex=ey=0;}
            ok=ok&&std::abs(v[0]-ex)<1e-5f&&std::abs(v[1]-ey)<1e-5f;
        }
        c->Unmap(read.Get(),0);
        if(!ok)return 40;
    }
    // Invalid native object vectors must not propagate NaN/Inf into NGX
    // or be mistaken for the original camera-reconstruction sentinel.
    input[6]=0x7e00;input[7]=0x3400; // NaN, finite
    input[8]=0xfc00;input[9]=0x3800; // -Inf, finite
    c->UpdateSubresource(motion.Get(),0,nullptr,input,w*4,0);
    for(const auto* contract:{&proof,&shifted}){
        if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),half.Get(),*contract)!=S_OK)return 41;
        c->CopyResource(halfRead.Get(),half.Get());
        if(FAILED(c->Map(halfRead.Get(),0,D3D11_MAP_READ,0,&map)))return 42;
        UINT16 values[4]{};std::memcpy(values,static_cast<const unsigned char*>(map.pData)+3*4,sizeof(values));
        c->Unmap(halfRead.Get(),0);
        for(auto v:values)if(v!=0)return 43;
    }
    // A 180-degree yaw moves all current visible points behind the
    // previous camera. Reject that projection, not the native objects.
    std::memset(input,0,sizeof(input));input[2]=0x3400;input[3]=0xb800;
    c->UpdateSubresource(motion.Get(),0,nullptr,input,w*4,0);
    auto setMatrix=[](DuniaCameraMotion& p) {
        sl::Constants k{};if(!cameraMatrices(p.camera,k))return false;
        for(unsigned i=0;i<4;++i){auto q=k.clipToPrevClip[i];
            p.nativeMatrixColumnMajor[i]=q.x;p.nativeMatrixColumnMajor[4+i]=q.y;
            p.nativeMatrixColumnMajor[8+i]=q.z;p.nativeMatrixColumnMajor[12+i]=q.w;}
        return true;
    };
    auto behind=proof;
    behind.camera.previousWorldToView[0].x=-1.f;
    behind.camera.previousWorldToView[2].z=-1.f;
    if(!setMatrix(behind))return 44;
    auto behindShifted=behind;
    behindShifted.objectConvention=DuniaObjectMotionConvention::currentViewportShifted;
    behindShifted.zeroSentinelPreserved=true;
    behindShifted.rasterJitter={float(w)/32.f,-float(h)/32.f};
    for(const auto* contract:{&behind,&behindShifted}){
        const bool corrected=contract==&behindShifted;
        if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),*contract)!=S_OK)return 45;
        c->CopyResource(read.Get(),out.Get());
        if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 46;
        for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
            float v[2];std::memcpy(v,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*8,8);
            const bool object=x==1&&y==0;
            ok=ok&&v[0]==(object?.25f+(corrected?1.f/32:0.f):0.f)&&
                v[1]==(object?-.5f-(corrected?1.f/32:0.f):0.f);
        }
        c->Unmap(read.Get(),0);if(!ok)return 47;
        if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),half.Get(),*contract)!=S_OK)return 48;
        c->CopyResource(halfRead.Get(),half.Get());
        if(FAILED(c->Map(halfRead.Get(),0,D3D11_MAP_READ,0,&map)))return 49;
        for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
            UINT16 v[2];std::memcpy(v,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4,4);
            const bool object=x==1&&y==0;
            ok=ok&&fromHalf(v[0])==(object?.25f+(corrected?1.f/32:0.f):0.f)&&
                fromHalf(v[1])==(object?-.5f-(corrected?1.f/32:0.f):0.f);
        }
        c->Unmap(halfRead.Get(),0);if(!ok)return 50;
    }
    // Invalid projective depth cannot fabricate a camera vector.
    // Preserve an independently valid nonzero object vector even when
    // the depth at that pixel is invalid; do not infer dense validity.
    for(auto& z:depthValues)z=.25f;
    depthValues[0]=std::numeric_limits<float>::quiet_NaN();
    depthValues[1]=std::numeric_limits<float>::infinity();
    depthValues[2]=-1.f;depthValues[3]=1.01f;
    c->UpdateSubresource(depth.Get(),0,nullptr,depthValues,w*4,0);
    if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),proof)!=S_OK)return 55;
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 56;
    float invalidDepthVectors[8]{};
    std::memcpy(invalidDepthVectors,map.pData,sizeof(invalidDepthVectors));c->Unmap(read.Get(),0);
    for(unsigned i=0;i<8;++i)if(invalidDepthVectors[i]!=(i==2?.25f:i==3?-.5f:0.f))return 57;
    for(auto& z:depthValues)z=.25f;
    c->UpdateSubresource(depth.Get(),0,nullptr,depthValues,w*4,0);
    // Positive W outside the previous screen is still valid motion.
    auto outside=proof;outside.camera.previousViewToClip[0].x=3.f;
    if(!setMatrix(outside)||e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),out.Get(),outside)!=S_OK)return 51;
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 52;
    float first[2];std::memcpy(first,map.pData,sizeof(first));c->Unmap(read.Get(),0);
    const float u=(.5f-outside.rasterJitter.x)/w;
    if(std::abs(first[0]-2.f*(u-.5f))>1e-5f||first[0]>=-.5f)return 53;
    // Camera-only must be independent of object data, including NaN/Inf,
    // while still retaining the input identity and frame checks.
    for(UINT i=0;i<w*h;++i){
        input[2*i]=i%3==0?0x7e00:i%3==1?0xfc00:0x3400;
        input[2*i+1]=0x3800;
    }
    c->UpdateSubresource(motion.Get(),0,nullptr,input,w*4,0);
    cameraOnly=proof;cameraOnly.cameraOnly=true;cameraOnly.objectMotionVerified=false;
    if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),nullptr,half.Get(),cameraOnly)))return 64;
    auto stale=cameraOnly;stale.motionFrame--;
    if(SUCCEEDED(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),half.Get(),stale)))return 65;
    bound=ms.Get();c->PSSetShaderResources(6,1,&bound);
    if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),half.Get(),cameraOnly)!=S_OK)return 66;
    check.Reset();c->PSGetShaderResources(6,1,check.GetAddressOf());
    if(check.Get()!=ms.Get())return 67;
    c->CopyResource(halfRead.Get(),half.Get());
    if(FAILED(c->Map(halfRead.Get(),0,D3D11_MAP_READ,0,&map)))return 68;
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        UINT16 bits[2];std::memcpy(bits,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4,4);
        const float u0=(x+.5f-cameraOnly.rasterJitter.x)/w,v0=(y+.5f-cameraOnly.rasterJitter.y)/h;
        ok=ok&&std::abs(fromHalf(bits[0])-.25f*(u0-.5f))<.0001f&&
            std::abs(fromHalf(bits[1])-.25f*(v0-.5f))<.0001f;
    }
    c->Unmap(halfRead.Get(),0);if(!ok)return 69;
    // Static camera and opposing raster jitter must not create motion.
    cameraOnly.camera.previousViewToClip=cameraOnly.camera.viewToClip;
    if(!setMatrix(cameraOnly))return 70;
    for(int sign:{1,-1}){
        cameraOnly.rasterJitter={sign*.375f,-sign*.25f};
        if(e.reconstructDuniaCameraMotion(ds.Get(),ms.Get(),half.Get(),cameraOnly)!=S_OK)return 71;
        c->CopyResource(halfRead.Get(),half.Get());
        if(FAILED(c->Map(halfRead.Get(),0,D3D11_MAP_READ,0,&map)))return 72;
        for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
            UINT16 bits[2];std::memcpy(bits,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4,4);
            ok=ok&&std::abs(fromHalf(bits[0]))<=1e-6f&&std::abs(fromHalf(bits[1]))<=1e-6f;
        }
        c->Unmap(halfRead.Get(),0);if(!ok)return 73;
    }
    bound=nullptr;c->PSSetShaderResources(6,1,&bound);
    return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    D3DFrameExecutor e;if(FAILED(e.initialize(c.Get(),d.Get())))return 2;
    constexpr UINT w=9,h=7;
    unsigned char data[w*h*2]{};
    for(UINT i=0;i<w*h;++i){data[2*i]=static_cast<unsigned char>(i*3);data[2*i+1]=static_cast<unsigned char>(255-i*2);}
    D3D11_TEXTURE2D_DESC x{};x.Width=w;x.Height=h;x.MipLevels=x.ArraySize=x.SampleDesc.Count=1;
    x.Format=DXGI_FORMAT_R8G8_UNORM;x.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{data,w*2,0};
    ComPtr<ID3D11Texture2D> raw,out;ComPtr<ID3D11ShaderResourceView> srv;
    if(FAILED(d->CreateTexture2D(&x,&init,raw.GetAddressOf()))||FAILED(d->CreateShaderResourceView(raw.Get(),nullptr,srv.GetAddressOf()))||
       FAILED(createNormalizedMotion(d.Get(),w,h,out.GetAddressOf())))return 3;
    // The source is deliberately bound in caller state; conversion must
    // restore it and the unrelated IA topology after dispatch.
    auto* v=srv.Get();c->PSSetShaderResources(5,1,&v);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    MotionDecode m{2.f,-.5f,-1.f,.25f,7,7,true,true,true,true};
    auto bad=m;bad.sourceFrame=6;
    if(SUCCEEDED(e.normalizeMotion(srv.Get(),out.Get(),bad)))return 4;
    bad=m;bad.encodingVerified=false;if(SUCCEEDED(e.normalizeMotion(srv.Get(),out.Get(),bad)))return 5;
    bad=m;bad.scaleY=std::numeric_limits<float>::infinity();if(SUCCEEDED(e.normalizeMotion(srv.Get(),out.Get(),bad)))return 6;
    if(FAILED(e.normalizeMotion(srv.Get(),out.Get(),m)))return 7;
    D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
    ComPtr<ID3D11ShaderResourceView> restored;c->PSGetShaderResources(5,1,restored.GetAddressOf());
    if(topology!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||restored.Get()!=srv.Get())return 8;
    ComPtr<ID3D11ShaderResourceView> alias;
    if(FAILED(d->CreateShaderResourceView(out.Get(),nullptr,alias.GetAddressOf()))||
       SUCCEEDED(e.normalizeMotion(alias.Get(),out.Get(),m)))return 9;
    ComPtr<ID3D11Texture2D> wrong;
    if(FAILED(createNormalizedMotion(d.Get(),8,h,wrong.GetAddressOf()))||
       SUCCEEDED(e.normalizeMotion(srv.Get(),wrong.Get(),m)))return 10;
    // Reuse the allocated output and cached shader on the next frame.
    m.frame=m.sourceFrame=8;m.scaleX=-1.f;m.biasX=.5f;
    if(FAILED(e.normalizeMotion(srv.Get(),out.Get(),m)))return 11;
    out->GetDesc(&x);x.Usage=D3D11_USAGE_STAGING;x.BindFlags=0;x.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> read;
    if(FAILED(d->CreateTexture2D(&x,nullptr,read.GetAddressOf())))return 12;
    c->CopyResource(read.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 13;
    bool ok=true;
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        float pixel[2];std::memcpy(pixel,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*8,8);
        const auto i=y*w+x;const float ex=float(data[2*i])/255.f*m.scaleX+m.biasX,ey=float(data[2*i+1])/255.f*m.scaleY+m.biasY;
        ok=ok&&std::isfinite(pixel[0])&&std::isfinite(pixel[1])&&std::abs(pixel[0]-ex)<1e-5f&&std::abs(pixel[1]-ey)<1e-5f;
    }
    c->Unmap(read.Get(),0);if(!ok)return 14;
    return checkCameraFallback(d.Get(),c.Get(),e);
}
