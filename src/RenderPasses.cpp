#include "RenderPasses.hpp"

#include <glm/gtc/constants.hpp>

void renderClassicPass(AppState& state,
                       ShaderProgram& program,
                       GLuint quadVao,
                       const glm::vec3& camPos,
                       const glm::mat3& camBasis,
                       int targetWidth,
                       int targetHeight,
                       float cameraFovDeg) {
    program.use();
    program.setVec2("resolution", glm::vec2(static_cast<float>(targetWidth), static_cast<float>(targetHeight)));
    program.setVec3("camPos", camPos);
    program.setMat3("camBasis", camBasis);
    program.setFloat("fovY", cameraFovDeg);
    program.setFloat("mass", state.classic.mass);
    program.setFloat("diskInner", state.classic.diskInner);
    program.setFloat("diskOuter", state.classic.diskOuter);
    program.setFloat("temp0", state.classic.temp0);
    program.setFloat("exposure", state.classic.exposure);
    program.setFloat("time", state.lensTime * 0.25f);
    program.setInt("maxSteps", state.classic.maxSteps);
    program.setInt("maxHits", state.classic.maxHits);
    program.setFloat("stepScale", state.classic.stepScale);
    program.setFloat("envRotation", state.lensTime * 0.02f);
    program.setFloat("backgroundBoost", state.starfieldEnabled ? state.lens.backgroundBoost : 0.0f);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, state.resources.envTex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, state.resources.planckTex);
    glBindVertexArray(quadVao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void renderLensingPass(AppState& state,
                       ShaderProgram& program,
                       GLuint quadVao,
                       const glm::vec3& camPos,
                       const glm::mat3& camBasis,
                       float tanHalfFov,
                       int targetWidth,
                       int targetHeight) {
    program.use();
    program.setVec2("resolution", glm::vec2(static_cast<float>(targetWidth), static_cast<float>(targetHeight)));
    program.setVec3("camPos", camPos);
    program.setMat3("camBasis", camBasis);
    program.setFloat("tanHalfFov", tanHalfFov);
    program.setFloat("timeSeconds", state.lensTime);
    program.setFloat("mass", state.lens.mass);
    glm::vec2 diskBounds = glm::vec2(state.lens.diskInner, state.lens.diskOuter) * state.lens.mass;
    program.setVec2("diskBounds", diskBounds);
    float diskTempKelvin = glm::mix(4000.0f, 14000.0f, state.lens.diskTemperature);
    program.setFloat("diskTempScale", diskTempKelvin);
    program.setFloat("exposure", state.lens.exposure);
    program.setInt("qualityMode", static_cast<int>(state.lens.quality));
    program.setFloat("deflectMin", state.resources.deflect.minB);
    program.setFloat("deflectMax", state.resources.deflect.maxB);
    program.setVec2("jitter", glm::vec2(0.0f));
    program.setFloat("envRotation", state.lensTime * 0.02f);
    program.setInt("enableDisk", state.lens.enableDisk ? 1 : 0);
    int bgFlag = (state.lens.enableBackground && state.starfieldEnabled) ? 1 : 0;
    program.setInt("enableBackground", bgFlag);
    program.setFloat("diskThickness", state.lens.diskThickness * state.lens.mass);
    program.setFloat("horizonRadius", 2.0f * state.lens.mass);
    program.setFloat("photonRadius", 3.0f * state.lens.mass);
    program.setFloat("cameraRadius", glm::length(camPos));
    program.setFloat("backgroundBoost", bgFlag ? state.lens.backgroundBoost : 0.0f);
    program.setFloat("turbulenceGain", state.lens.turbulence);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, state.resources.envTex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, state.resources.planckTex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_1D, state.resources.deflect.texture);
    glBindVertexArray(quadVao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}
