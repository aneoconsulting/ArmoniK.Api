#pragma once

#include "gmock/gmock.h"

#include "logger/writer.h"
#include "utils/string_view.h"

class MockWriter : public armonik::api::common::logger::IWriter {
public:
  MOCK_METHOD(void, write, (armonik::api::common::logger::Level level, armonik::api::string_view message), (override));
};
