#version 460

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D screenTexture;

void main() {
    // 1st value controls the thickness of the line, smaller = thinner
	vec2 pixelSize = 0.3 / vec2(textureSize(screenTexture, 0));
    vec4 sceneColor = texture(screenTexture, vTexCoord);
    vec2 offset[9] = vec2[](
        vec2(-pixelSize.x,  pixelSize.y), // top-left
        vec2( 0.0,          pixelSize.y), // top-center
        vec2( pixelSize.x,  pixelSize.y), // top-right
        vec2(-pixelSize.x,  0.0),         // center-left
        vec2( 0.0,          0.0),         // center-center
        vec2( pixelSize.x,  0.0),         // center-right
        vec2(-pixelSize.x, -pixelSize.y), // bottom-left
        vec2( 0.0,         -pixelSize.y), // bottom-center
        vec2( pixelSize.x, -pixelSize.y)  // bottom-right
    );

    // Sobel kernels
    // Horizontal (Gx)
    float Gx[9] = float[](
        -1.0,  0.0,  1.0,
        -2.0,  0.0,  2.0,
        -1.0,  0.0,  1.0
    );
    
    // Vertical (Gy)
    float Gy[9] = float[](
        -1.0, -2.0, -1.0,
         0.0,  0.0,  0.0,
         1.0,  2.0,  1.0
    );

    // Sample neighbors and convert to grayscale intensity
    float intensities[9];
    for(int i = 0; i < 9; i++) {
        vec3 color = texture(screenTexture, vTexCoord + offset[i]).rgb;
        // Standard luma conversion coefficients
        intensities[i] = dot(color, vec3(0.299, 0.587, 0.114));
    }

    // Accumulate horizontal and vertical gradients
    float edgeX = 0.0;
    float edgeY = 0.0;
    
    for(int i = 0; i < 9; i++) {
        edgeX += intensities[i] * Gx[i];
        edgeY += intensities[i] * Gy[i];
    }

    // Calculate total gradient magnitude
    float magnitude = sqrt((edgeX * edgeX) + (edgeY * edgeY));

    // Darken sharp edges while retaining the original scene color elsewhere.
    float edge = smoothstep(0.12, 0.3, magnitude);
    fragColor = vec4(mix(sceneColor.rgb, vec3(0.0), edge), sceneColor.a);
}
