/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// CLASS HEADER
#include <dali/internal/update/rendering/scene-graph-visual-renderer.h>

// INTERNAL INCLUDES
#include <dali/internal/update/common/property-resetter.h>
#include <dali/internal/update/rendering/scene-graph-renderer.h>

// TODO : We want to make extra size don't got effort by mEffectiveScaleEnabled in future. For now, just make we got effort it, as current dali-ui shader implements.
#define EXTRA_SIZE_CHECK_EFFECTIVE_SCALE_ENABLED

namespace DALI_NAMESPACE::Internal::SceneGraph
{
#ifdef DEBUG_ENABLED
extern Debug::Filter* gSceneGraphRendererLogFilter; ///< Defined at scene-graph-renderer.cpp
#endif
namespace VisualRenderer
{
void VisualProperties::GetVisualTransformedUpdateArea(Vector4& updateArea, float effectiveScale) noexcept
{
  auto& coefficient = mCoefficient;

  // Recalculate only if coefficient need to be updated.
  if(!coefficient.IsCoefficientCalculated())
  {
    // VisualProperty
    const Vector2 transformOffset         = mTransformOffset.Get();
    const Vector4 transformOffsetSizeMode = mTransformOffsetSizeMode.Get();
    const Vector2 transformSize           = mTransformSize.Get();
    const Vector2 transformOrigin         = mTransformOrigin.Get();
    const Vector2 transformPivot          = mTransformPivot.Get();
    const Vector2 extraSize               = mExtraSize.Get();

    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "transform size        %5.3f %5.3f\n", transformSize.x, transformSize.y);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "transform size mode   %.0f %.0f\n", transformOffsetSizeMode.z, transformOffsetSizeMode.w);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "transform offset      %5.3f %5.3f\n", transformOffset.x, transformOffset.y);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "transform offset mode %.0f %.0f\n", transformOffsetSizeMode.x, transformOffsetSizeMode.y);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "transform origin      %5.3f %5.3f\n", transformOrigin.x, transformOrigin.y);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "transform anchor      %5.3f %5.3f\n", transformPivot.x, transformPivot.y);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "extra size            %5.3f %5.3f\n", extraSize.x, extraSize.y);

    // const Vector2 visualSize = Vector2(Dali::Lerp(transformOffsetSizeMode.z, originalWH.x * transformSize.x, transformSize.x * actualEffectiveScale),
    //                                    Dali::Lerp(transformOffsetSizeMode.w, originalWH.y * transformSize.y, transformSize.y * actualEffectiveScale)) +
    //                            extraSize * effectiveScale;
    // const Vector2 visualOffset = Vector2(Dali::Lerp(transformOffsetSizeMode.x, originalWH.x * transformOffset.x, transformOffset.x * actualEffectiveScale),
    //                                      Dali::Lerp(transformOffsetSizeMode.y, originalWH.y * transformOffset.y, transformOffset.y * actualEffectiveScale)) +
    //                              originalXY;

    // const float decoratedBorderlineWidth = std::max((1.0f + Dali::Clamp(borderlineOffset, -1.0f, 1.0f)) * borderlineWidth, 2.0f * blurRadius) * effectiveScale;
    // const Vector2 decoratedVisualSize    = visualSize + Vector2(decoratedBorderlineWidth, decoratedBorderlineWidth);

    // Note : vertexPosition.xy = aPosition * decoratedVisualSize
    //                          + pivot * visualSize
    //                          + origin * uSize.xy
    //                          + visualOffset;

    // Calculate same logic of visual's vertex shader transform.
    // minVertexPosition = -0.5f * decoratedVisualSize + transformPivot * visualSize + transformOrigin * originalWH.xy + visualOffset
    // maxVertexPosition =  0.5f * decoratedVisualSize + transformPivot * visualSize + transformOrigin * originalWH.xy + visualOffset

    // Update cached VisualTransformedUpdateSizeCoefficientCache

    // Note : vertexPosition = (XA * aPosition + XB) * originalWH + (CA * aPosition + CB) * actualEffectiveScale + (CC * aPosition + CD) * effectiveScale + Vector2(D, D) * aPosition + originalXY

    // XA = transformSize * (1.0 - transformOffsetSizeMode.zw)
    // XB = transformSize * (1.0 - transformOffsetSizeMode.zw) * transformPivot
    //    + transformOffset * (1.0 - transformOffsetSizeMode.xy)
    //    + transformOrigin
    // CA = transformSize * transformOffsetSizeMode.zw
    // CB = transformSize * transformOffsetSizeMode.zw * transformPivot
    //    + transformOffset * transformOffsetSizeMode.xy
    // CC = extraSize
    // CD = extraSize * transformPivot
    // D = max((1.0 + clamp(borderlineOffset, -1.0, 1.0)) * borderlineWidth, 2.0 * blurRadius)

    coefficient.coefXA = transformSize * Vector2(1.0f - transformOffsetSizeMode.z, 1.0f - transformOffsetSizeMode.w);
    coefficient.coefXB = coefficient.coefXA * transformPivot + transformOffset * Vector2(1.0f - transformOffsetSizeMode.x, 1.0f - transformOffsetSizeMode.y) + transformOrigin;
#ifdef EXTRA_SIZE_CHECK_EFFECTIVE_SCALE_ENABLED
    coefficient.coefCA = transformSize * Vector2(transformOffsetSizeMode.z, transformOffsetSizeMode.w) + extraSize;
    coefficient.coefCB = coefficient.coefCA * transformPivot + transformOffset * Vector2(transformOffsetSizeMode.x, transformOffsetSizeMode.y);
    coefficient.coefCC = Vector2::ZERO;
    coefficient.coefCD = coefficient.coefCC * transformPivot;
#else
    coefficient.coefCA = transformSize * Vector2(transformOffsetSizeMode.z, transformOffsetSizeMode.w);
    coefficient.coefCB = coefficient.coefCA * transformPivot + transformOffset * Vector2(transformOffsetSizeMode.x, transformOffsetSizeMode.y);
    coefficient.coefCC = extraSize;
    coefficient.coefCD = coefficient.coefCC * transformPivot;
#endif

    coefficient.MarkCoefficientCalculated();
  }

  // Calculate vertex position by coefficient
  // It will reduce the number of operations

  // const Vector2 minVertexPosition = (XA * -0.5 + XB) * originalWH + (CA * -0.5 + CB) * AS + (CC * -0.5 + CD) * ES + Vector2(D, D) * -0.5 * ES + originalXY;
  // const Vector2 maxVertexPosition = (XA * +0.5 + XB) * originalWH + (CA * +0.5 + CB) * AS + (CC * +0.5 + CD) * ES + Vector2(D, D) * +0.5 * ES + originalXY;

  // When we set
  // basicVertexPosition = XB * originalWH + CB * AS + CD * ES + originalXY
  // scaleVertexPosition = XA * originalWH + CA * AS + CC * ES + D * ES

  // --> minVertexPosition = basicVertexPosition + scaleVertexPosition * -0.5
  //     maxVertexPosition = basicVertexPosition + scaleVertexPosition * +0.5

  // Then, resultPosition = basicVertexPosition
  //       resultSize     = scaleVertexPosition

  const Vector2 originalXY = Vector2(updateArea.x, updateArea.y);
  const Vector2 originalWH = Vector2(updateArea.z, updateArea.w);

  const bool  effectiveScaleEnabled = (mEffectiveScaleEnabled.Get() > 0.5f);
  const float actualEffectiveScale  = effectiveScaleEnabled ? effectiveScale : 1.0f;
  DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "effective scale %5.3f (used : %d) -> actual %5.3f\n", effectiveScale, effectiveScaleEnabled, actualEffectiveScale);

  const Vector2 basicVertexPosition = coefficient.coefXB * originalWH + coefficient.coefCB * actualEffectiveScale + coefficient.coefCD * effectiveScale + originalXY;
  const Vector2 scaleVertexPosition = coefficient.coefXA * originalWH + coefficient.coefCA * actualEffectiveScale + coefficient.coefCC * effectiveScale;

  updateArea = Vector4(basicVertexPosition.x,
                       basicVertexPosition.y,
                       scaleVertexPosition.x,
                       scaleVertexPosition.y);

  DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "%f %f %f %f--> %f %f %f %f\n", originalXY.x, originalXY.y, originalWH.width, originalWH.height, updateArea.x, updateArea.y, updateArea.z, updateArea.w);
}

bool VisualProperties::PrepareProperties()
{
  bool rendererUpdated = mCoefficient.IsUpdated();
  mCoefficient.ResetFlag();
  return rendererUpdated;
}

void DecoratedVisualBorderlineProperties::GetVisualTransformedUpdateArea(Vector4& updateArea, float effectiveScale) noexcept
{
  auto& decoratedCoefficient = mCoefficient;

  // Extra padding information for anti-alias
  const float extraPadding = 2.0f;

  // Recalculate only if coefficient need to be updated.
  if(!decoratedCoefficient.IsCoefficientCalculated())
  {
    // DecoratedVisualProperty
    const float borderlineWidth  = mBorderlineWidth.Get();
    const float borderlineOffset = mBorderlineOffset.Get();
    const float blurRadius       = mBlurRadius.Get();

    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "borderline width  %5.3f\n", borderlineWidth);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "borderline offset %5.3f\n", borderlineOffset);
    DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "blur radius       %5.3f\n", blurRadius);

    // D coefficients be used only decoratedVisual.
    // It can be calculated parallely with visual transform.
    decoratedCoefficient.coefD = (1.0f + Dali::Clamp(borderlineOffset, -1.0f, 1.0f)) * borderlineWidth + (2.0f * blurRadius);

    decoratedCoefficient.MarkCoefficientCalculated();
  }

  DALI_LOG_INFO(gSceneGraphRendererLogFilter, Debug::Verbose, "%f %f %f %f--> %f %f %f %f\n", updateArea.x, updateArea.y, updateArea.z, updateArea.w, updateArea.x, updateArea.y, updateArea.z + decoratedCoefficient.coefD * effectiveScale + extraPadding, updateArea.w + decoratedCoefficient.coefD * effectiveScale + extraPadding);

  updateArea.z += decoratedCoefficient.coefD * effectiveScale + extraPadding;
  updateArea.w += decoratedCoefficient.coefD * effectiveScale + extraPadding;
}

bool DecoratedVisualBorderlineProperties::PrepareProperties()
{
  bool rendererUpdated = mCoefficient.IsUpdated();
  mCoefficient.ResetFlag();
  return rendererUpdated;
}

} // namespace VisualRenderer
} //namespace DALI_NAMESPACE::Internal::SceneGraph
