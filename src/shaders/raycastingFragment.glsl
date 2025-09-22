#version 440 core
#define MAX_NUM_PARTICLES 500

out vec4 fragColor;

in vec2 UV;

uniform mat4 viewMatrixInv;
uniform float aspectRatio;
uniform float w;
uniform float near;
uniform float far;

uniform float particleRadius;

uniform sampler2D eyeZTexture;

uniform int normalsFlag;

layout (std140) uniform particlesBlock
{
    vec4 particlesPos[MAX_NUM_PARTICLES];
    int particlesNb;
};

struct LightSource
{
	vec3 position;
	vec3 color;
	float intensity;
};

uniform LightSource lightSource;

struct Material
{
	vec3 albedo;
	float shininess;
	float ks;
	float kd;
};

uniform Material material;

struct Ray
{
    vec3 origin;
    vec3 direction;
};

float densityKernel(vec3 samplingPos, vec3 partPos, float R)
{
    float dist = distance(samplingPos, partPos);

    if (dist >= R)
    {
        return 0.0;
    }
    else
    {
        return pow(1.0 - dist / R, 3.0);
    }
}

float getDensity(vec3 samplingPos, float smoothingRadius)
{
    float R = smoothingRadius * particleRadius;

    float sum = 0.0;
    for (int i = 0; i < particlesNb; i++)
    {
        sum += densityKernel(samplingPos, vec3(particlesPos[i]), R);
    }
    return sum;
}

vec3 densityKernelGradient(vec3 samplingPos, vec3 partPos, float R)
{
    float dist = distance(samplingPos, partPos);

    if (dist >= R)
    {
        return vec3(0.0);
    }
    else
    {
        return 3.0 / R * pow(1.0 - dist / R, 2.0) * normalize(partPos - samplingPos);
    }
}

vec3 getDensityGradient(vec3 samplingPos, float smoothingRadius)
{
    float R = smoothingRadius * particleRadius;

    vec3 sum = vec3(0.0);
    for (int i = 0; i < particlesNb; i++)
    {
        sum += densityKernelGradient(samplingPos, vec3(particlesPos[i]), R);
    }
    return sum;
}

float PCAKernel(vec3 samplingPos, vec3 partPos, float R)
{
    return max(0.0, 1.0 - pow(distance(samplingPos, partPos) / R, 3.0));
}

mat3 computeCovarianceMatrix(vec3 samplingPos, float smoothingRadius)
{
    float h = smoothingRadius * particleRadius;

    float sumWeights = 0.0;
    float nbPoints = 0;
    vec3 meanP = vec3(0.0);
    for (int i = 0; i < particlesNb; i++)
    {
        float weight = PCAKernel(samplingPos, vec3(particlesPos[i]), h);
        sumWeights += weight;
        meanP += weight * vec3(particlesPos[i]);

        if (weight > 0.01)
        {
            nbPoints++;
        }
    }
    meanP /= sumWeights;

    mat3 covarianceMatrix = mat3(0.0);
    for (int i = 0; i < particlesNb; i++)
    {
        float weight = PCAKernel(samplingPos, vec3(particlesPos[i]), h);
        vec3 centeredP = vec3(particlesPos[i]) - meanP;
        covarianceMatrix += weight * outerProduct(centeredP, centeredP);
    }
    covarianceMatrix /= sumWeights;

    if (nbPoints > 5)
        return covarianceMatrix;
    else
        return mat3(0.0);
}

float computeResidual(mat3 S)
{
    return pow(S[0][1], 2) + pow(S[0][2], 2) + pow(S[1][2], 2);
}

vec3 computeEigenVector(mat3 S)
{
    if (S == mat3(0.0))
    {
        return vec3(0.0);
    }

    // Initialize E, containing the eigenvectors
    mat3 E = mat3(1.0);

    const float epsilon = 0.001;
    while (computeResidual(S) > epsilon)
    {
        // First find the pivot, ie the biggest non-diagonal element
        int k = 0;
        int l = 1;
        if (abs(S[0][2]) > abs(S[0][1]) && abs(S[0][2]) > abs(S[1][2]))
        {
            k = 0;
            l = 2;
        }
        else if (abs(S[1][2]) > abs(S[0][1]))
        {
            k = 1;
            l = 2;
        }

        float p = S[k][l];

        float y = (S[l][l] - S[k][k]) / 2.0;
        float d = abs(y) + sqrt(p * p + y * y);
        float r = sqrt(p * p + d * d);

        float c = d / r;
        float s = p / r;
        float t = p * p / d;

        if (y < 0.0)
        {
            s = -s;
            t = -t;
        }

        mat2 R = mat2(    c, -s,
                          s, c    );

        S[k][l] = 0.0;
        S[k][k] -= t;
        S[l][l] += t;

        for (int i = 0; i < k; ++i)
        {
            vec2 result = R * vec2( S[i][k], S[i][l] );

            S[i][k] = result[0];
            S[i][l] = result[1];
        }

        for (int i = k + 1; i < l; ++i)
        {
            vec2 result = R * vec2( S[k][i], S[i][l] );

            S[k][i] = result[0];
            S[i][l] = result[1];
        }

        for (int i = l + 1; i < 3; ++i)
        {
            vec2 result = R * vec2( S[k][i], S[l][i] );

            S[k][i] = result[0];
            S[l][i] = result[1];
        }

        for (int i = 0; i < 3; ++i)
        {
            vec2 result = R * vec2( E[i][k], E[i][l] );

            E[i][k] = result[0];
            E[i][l] = result[1];
        }
    }

    int iMin = 0;
    float minEigenValue = abs(S[0][0]);

    if (abs(S[1][1]) < minEigenValue)
    {
        iMin = 1;
        minEigenValue = abs(S[1][1]);
    }
    if (abs(S[2][2]) < minEigenValue)
    {
        iMin = 2;
        minEigenValue = abs(S[2][2]);
    }

    return normalize( vec3(E[0][iMin], E[1][iMin], E[2][iMin]) );
}

Ray generateRay(vec2 uv)
{
    vec3 viewRight = normalize (vec3 (viewMatrixInv[0]));
    vec3 viewUp = normalize (vec3 (viewMatrixInv[1]));
    vec3 viewDir = -normalize (vec3 (viewMatrixInv[2]));

    vec3 eye = vec3 (viewMatrixInv[3]);
    vec3 rayDirection = normalize (viewDir + ((uv.x - 0.5) * aspectRatio * w) * viewRight + (uv.y - 0.5) * w * viewUp);

    return Ray(eye, rayDirection);
}

void main()
{
    Ray ray = generateRay(UV);

    float eyeZ = (far - near) * texture( eyeZTexture, UV ).r + near;
    float estimatedDist = eyeZ / dot(ray.direction, -normalize (vec3 (viewMatrixInv[2])));

    float currentDistToOrigin = estimatedDist;
    float step = particleRadius * 0.4;
    bool alertZone = false;
    float density = getDensity(ray.origin + currentDistToOrigin * ray.direction, 1.0);
    const float threshold = 0.1;
    const float epsilon = 0.001;
    while (abs(density - threshold) > epsilon)
    {
        if (density > threshold && step > 0.0 || density < threshold && step < 0.0)
        {
            step *= -0.5;
        }
        if (!alertZone && density > 0.01)
        {
            alertZone = true;
            step /= 5.0;
        }
        if (alertZone && density < 0.01)
        {
            alertZone = false;
            step *= 5.0;
        }

        currentDistToOrigin += step;
        density = getDensity(ray.origin + currentDistToOrigin * ray.direction, 1.0);

        if (currentDistToOrigin > far || currentDistToOrigin < near)
        {
            discard;
        }
    }

    vec3 p = ray.origin + currentDistToOrigin * ray.direction;

    vec3 n1;
    
    if (normalsFlag == 1)
    {
        n1 = normalize(-getDensityGradient(p, 1.0));
    }
    else
    {
        n1 = normalize(-getDensityGradient(p, 3.0));
    }

    mat3 covarianceMatrix = computeCovarianceMatrix(p, 3.0);
    vec3 n2 = computeEigenVector(covarianceMatrix);
    if (dot(n1, n2) < 0.0)
    {
        n2 = -n2;
    }

    const float k = 0.998;
    const float d = 10.0;
    float w = min(1.0, exp(d * (dot(n1, n2) - k)));
    vec3 n;

    if (normalsFlag == 0)
    {
        n = (1.0 - w) * n1 + w * n2;
    }
    else if (normalsFlag == 1 || normalsFlag == 2)
    {
        n = n1;
    }
    else
    {
        n = n2;
    }

    n = normalize(n);

	vec3 wi = normalize (lightSource.position - p);
	vec3 wo = normalize (ray.origin - p);
	
	vec3 fd = material.kd * material.albedo;
	vec3 wh = normalize (wi + wo);
	vec3 fs = vec3 (1.0) * material.ks * pow (max (0.0, dot (wh, n)), material.shininess);
    vec3 Li = lightSource.color *lightSource.intensity;
	vec3 radiance =  Li * (fd + fs) * max (0.0, dot (n, wi));
    fragColor = vec4 (radiance, 1.0); // Building an RGBA value from an RGB one. 
}