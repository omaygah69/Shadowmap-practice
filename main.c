#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

#if defined(PLATFORM_DESKTOP)
    #define GLSL_VERSION 330
#else
    #define GLSL_VERSION 120
#endif

#define SHADOWMAP_RESOLUTION 1024

static RenderTexture2D LoadShadowmapTexture(int width, int height);
static void UnloadShadowmapTexture(RenderTexture2D target);
static void DrawScene(Model cube, Model bassAmp);

int main()
{
    const int screen_width = 1280;
    const int screen_height = 720;

    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(screen_width, screen_height, "nyahallo");
    
    Camera camera = {0};
    camera.position = (Vector3){10.0f, 10.0f, 10.0f};
    camera.target = Vector3Zero();
    camera.projection = CAMERA_PERSPECTIVE;
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f,};
    camera.fovy = 45.0f;

    Shader shadowShader = LoadShader(TextFormat("shadowmap.vs", GLSL_VERSION),
                                     TextFormat("shadowmap.fs", GLSL_VERSION));
                                     
    shadowShader.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(shadowShader, "viewPos");
    
    Vector3 lightDir = Vector3Normalize((Vector3){ 0.35f, -1.0f, -0.35});
    Color lightColor = WHITE;
    Vector4 lightColorNormalized = ColorNormalize(lightColor);
    int lightDirLoc = GetShaderLocation(shadowShader, "lightDir");
    int lightColorLoc = GetShaderLocation(shadowShader, "lightColor");
    SetShaderValue(shadowShader, lightDirLoc, &lightDir, SHADER_UNIFORM_VEC3);
    SetShaderValue(shadowShader, lightColorLoc, &lightColorNormalized, SHADER_UNIFORM_VEC4);
    int ambientLoc = GetShaderLocation(shadowShader, "ambient");
    float ambient[4] = { 0.1f, 0.1f, 0.1f, 1.0f };
    SetShaderValue(shadowShader, ambientLoc, ambient, SHADER_UNIFORM_VEC4);
    int lightVPLoc = GetShaderLocation(shadowShader, "lightVP");
    int shadowMapLoc = GetShaderLocation(shadowShader, "shadowMap");
    int shadowMapResolution = SHADOWMAP_RESOLUTION;
    SetShaderValue(shadowShader, GetShaderLocation(shadowShader, "shadowMapResolution"), &shadowMapResolution, SHADER_UNIFORM_INT);

    Model cube = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    cube.materials[0].shader = shadowShader;
    Model bassAmplifier = LoadModel("before_concert.glb");
    for(int i = 0; i < bassAmplifier.materialCount; i++) bassAmplifier.materials[i].shader = shadowShader;
    int animCount = 0;

    RenderTexture2D shadowMap = LoadShadowmapTexture(SHADOWMAP_RESOLUTION, SHADOWMAP_RESOLUTION);

    Camera3D lightCamera = {0};
    lightCamera.position = Vector3Scale(lightDir, -15.0f);
    lightCamera.target = Vector3Zero();
    lightCamera.projection = CAMERA_ORTHOGRAPHIC;
    lightCamera.up = (Vector3) { 0.0f, 1.0f, 0.0f};
    lightCamera.fovy = 20.0f;

    int frameCounter = 0;

    Matrix lightView = {0};
    Matrix lightProj = {0};
    Matrix lightViewProj = {0};
    int textureActiveSlot = 10;
    
    SetTargetFPS(60);

    while(!WindowShouldClose())
    {
        float deltaTime = GetFrameTime();
        Vector3 cameraPos = camera.position;
        SetShaderValue(shadowShader, shadowShader.locs[SHADER_LOC_VECTOR_VIEW], &cameraPos, SHADER_UNIFORM_VEC3);
        UpdateCamera(&camera, CAMERA_ORBITAL);

        frameCounter++;
        const float cameraSpeed = 0.05f;
        if (IsKeyDown(KEY_W))
        {
            if (lightDir.x < 0.6f) lightDir.x += cameraSpeed*60.0f*deltaTime;
        }
        if (IsKeyDown(KEY_A))
        {
            if (lightDir.x > -0.6f) lightDir.x -= cameraSpeed*60.0f*deltaTime;
        }
        if (IsKeyDown(KEY_S))
        {
            if (lightDir.z < 0.6f) lightDir.z += cameraSpeed*60.0f*deltaTime;
        }
        if (IsKeyDown(KEY_D))
        {
            if (lightDir.z > -0.6f) lightDir.z -= cameraSpeed*60.0f*deltaTime;
        }

        lightDir = Vector3Normalize(lightDir);
        lightCamera.position = Vector3Scale(lightDir, -15.0f);
        SetShaderValue(shadowShader, lightDirLoc, &lightDir, SHADER_UNIFORM_VEC3);
        
        BeginTextureMode(shadowMap);
        ClearBackground(WHITE);
        BeginMode3D(lightCamera);
        lightView = rlGetMatrixModelview();
        lightProj = rlGetMatrixProjection();
        DrawScene(cube, bassAmplifier);
        EndMode3D();
        EndTextureMode();

        lightViewProj = MatrixMultiply(lightView, lightProj);

        BeginDrawing();
        ClearBackground(SKYBLUE);
        SetShaderValueMatrix(shadowShader, lightVPLoc, lightViewProj);
        rlEnableShader(shadowShader.id);
        rlActiveTextureSlot(textureActiveSlot);
        rlEnableTexture(shadowMap.depth.id);
        rlSetUniform(shadowMapLoc, &textureActiveSlot, SHADER_UNIFORM_INT, 1);
        
        BeginMode3D(camera);
        DrawScene(cube, bassAmplifier);
        EndMode3D();
        EndDrawing();
        if (IsKeyPressed(KEY_F)) TakeScreenshot("ss.png");
    }

    UnloadShader(shadowShader);
    UnloadModel(cube);
    UnloadModel(bassAmplifier);
    UnloadRenderTexture(shadowMap);

    CloseWindow();
    return 0;
}

static RenderTexture2D LoadShadowmapTexture(int width, int height)
{
    RenderTexture2D target = {0};

    target.id = rlLoadFramebuffer();
    target.texture.width = width;
    target.texture.height = height;

    if(target.id > 0){
        rlEnableFramebuffer(target.id);

        target.depth.id = rlLoadTextureDepth(width, height, false);
        target.depth.width = width;
        target.depth.height = height;
        target.depth.format = 19;
        target.depth.mipmaps = 1;
        rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        if (rlFramebufferComplete(target.id)) TRACELOG(LOG_INFO, "FBO: [ID %i] Framebuffer object created successfully", target.id);
        rlDisableFramebuffer();
    }
    else TRACELOG(LOG_WARNING, "FBO: Framebuffer object can not be created");
    return target;
}

static void UnloadShadowmapTexture(RenderTexture2D target)
{
    if(target.id > 0){
        rlUnloadFramebuffer(target.id);
    }
}

static void DrawScene(Model cube, Model bassAmp)
{
    DrawModelEx(cube, Vector3Zero(), (Vector3) { 0.0f, 1.0f, 0.0f }, 0.0f, (Vector3) { 10.0f, 1.0f, 10.0f }, BEIGE);
    DrawModelEx(bassAmp, (Vector3) { 0.0f, 0.5f, 0.0f }, (Vector3) { 0.0f, 1.0f, 0.0f }, 0.0f, (Vector3) { 2.0f, 2.0f, 2.0f }, WHITE);
}
