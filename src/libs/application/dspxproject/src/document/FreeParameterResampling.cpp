// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "FreeParameterResampling_p.h"

#include <cmath>

#include <QtMath>

#include <dspxmodelORM/FreeValueDataArray.h>
#include <dspxproject/ClipboardData.h>

#include <singercatalog/ArchitectureInfo.h>

namespace DspxProject {

    namespace {

        int ceilToIndex(int position) {
            const int step = dspx::FreeValueDataArray::step();
            return position / step + (position % step > 0);
        }
    }

    QVariant FreeParameterResampling::sample(const FreeParameterClipboardData &data, double position) {
        const int step = dspx::FreeValueDataArray::step();
        double relativePosition = position - data.offset;
        const double nearest = std::round(relativePosition / step) * step;
        if (qFuzzyIsNull(relativePosition - nearest))
            relativePosition = nearest;
        if (!(relativePosition >= 0 && relativePosition < static_cast<double>(data.values.size()) * step))
            return {};
        const int leftIndex = static_cast<int>(relativePosition / step);
        const double fraction = (relativePosition - static_cast<double>(leftIndex) * step) / step;
        const auto &leftValue = data.values.at(leftIndex);
        if (!leftValue.isValid() || fraction == 0)
            return leftValue;
        const int rightIndex = leftIndex + 1;
        if (rightIndex >= data.values.size() || !data.values.at(rightIndex).isValid())
            return {};
        const double left = SingerCatalog::ParameterInfo::fromDspxModelValue(leftValue.toInt());
        const double right = SingerCatalog::ParameterInfo::fromDspxModelValue(data.values.at(rightIndex).toInt());
        return SingerCatalog::ParameterInfo::toDspxModelValue(left + (right - left) * fraction);
    }

    FreeParameterClipboardData FreeParameterResampling::capture(const dspx::FreeValueDataArray *array, int start, int end) {
        const int step = dspx::FreeValueDataArray::step();
        const int firstIndex = start / step;
        const int endIndex = ceilToIndex(end) + 1;
        return {
            .length = end - start,
            .offset = firstIndex * step - start,
            .values = array->slice(firstIndex, endIndex - firstIndex),
        };
    }

    bool FreeParameterResampling::requiresResampling(const FreeParameterClipboardData &data, int targetStart) {
        const int step = dspx::FreeValueDataArray::step();
        if ((targetStart + data.offset) % step == 0)
            return false;
        for (int index = 0; index < data.values.size(); ++index) {
            if (!data.values.at(index).isValid())
                continue;
            const qint64 position = static_cast<qint64>(data.offset) + static_cast<qint64>(index) * step;
            if (position >= 0 && position < data.length)
                return true;
            if (index + 1 < data.values.size() && data.values.at(index + 1).isValid() &&
                position < data.length && position + step > 0) {
                return true;
            }
        }
        return false;
    }

    FreeParameterResampling::Result FreeParameterResampling::resample(const FreeParameterClipboardData &data, int targetStart) {
        const int step = dspx::FreeValueDataArray::step();
        Result result;
        result.firstIndex = ceilToIndex(targetStart);
        const int endIndex = ceilToIndex(targetStart + data.length);
        result.values.reserve(endIndex - result.firstIndex);
        for (int index = result.firstIndex; index < endIndex; ++index)
            result.values.append(sample(data, index * step - targetStart));
        return result;
    }

}
