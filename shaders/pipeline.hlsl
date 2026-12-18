Texture2D<float4> source : register(t0);
Texture2D<float4> neural : register(t1);
RWTexture2D<float4> target : register(u0);
cbuffer Constants : register(b0)
{
    uint width;
    uint height;
    uint mode;
    float opacity;
    float colorStrength;
    float transferStrength;
    float paperWhite;
    float padding;
}

float decodeChannel(float x)
{
    return x <= 0.04045 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
}

float encodeChannel(float x)
{
    x = saturate(x);
    return x <= 0.0031308 ? 12.92 * x : 1.055 * pow(x, 1.0 / 2.4) - 0.055;
}

float3 decode(float3 x) { return float3(decodeChannel(x.r), decodeChannel(x.g), decodeChannel(x.b)); }
float3 encode(float3 x) { return float3(encodeChannel(x.r), encodeChannel(x.g), encodeChannel(x.b)); }

float4 linearSample(Texture2D<float4> tex, uint2 pixel, bool useAlpha, bool encoded)
{
    uint sw, sh;
    tex.GetDimensions(sw, sh);
    float2 uv = (float2(pixel) + 0.5) * float2(sw, sh) / float2(width, height) - 0.5;
    int2 lo = int2(floor(uv));
    int2 high = int2(sw, sh) - 1;
    float2 f = frac(uv);
    float4 a = tex.Load(int3(clamp(lo, 0, high), 0));
    float4 b = tex.Load(int3(clamp(lo + int2(1, 0), 0, high), 0));
    float4 c = tex.Load(int3(clamp(lo + int2(0, 1), 0, high), 0));
    float4 d = tex.Load(int3(clamp(lo + 1, 0, high), 0));
    if (!useAlpha) {
        a.a = 1.0;
        b.a = 1.0;
        c.a = 1.0;
        d.a = 1.0;
    }
    a.rgb = (encoded ? decode(a.rgb) : a.rgb) * a.a;
    b.rgb = (encoded ? decode(b.rgb) : b.rgb) * b.a;
    c.rgb = (encoded ? decode(c.rgb) : c.rgb) * c.a;
    d.rgb = (encoded ? decode(d.rgb) : d.rgb) * d.a;
    float4 value = lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
    return float4(value.a > 0.0 ? value.rgb / value.a : 0.0, value.a);
}

[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= width || tid.y >= height)
        return;
    if (mode == 0) {
        // Model input uses the SDR signal in an FP16 resource; light-space filtering precedes encoding.
        target[tid.xy] = float4(encode(linearSample(source, tid.xy, true, true).rgb / paperWhite), 1.0);
    } else if (mode == 1) {
        target[tid.xy] = float4(-8.0, -8.0, -8.0, -8.0);
    } else if (mode == 6) {
        target[tid.xy] = float4(saturate(source.Load(int3(tid.xy, 0)).rgb), 1.0);
    } else {
        float4 a = linearSample(source, tid.xy, true, true);
        float3 b = linearSample(neural, tid.xy, mode == 3, true).rgb;
        if (mode == 2) {
            b *= paperWhite;
            const float3 weights = float3(0.2126, 0.7152, 0.0722);
            float3 delta = b - a.rgb;
            float luminanceDelta = dot(delta, weights);
            b = a.rgb + luminanceDelta * transferStrength + (delta - luminanceDelta) * colorStrength;
        }
        target[tid.xy] = float4(encode(lerp(a.rgb, b, opacity)), a.a);
    }
}
