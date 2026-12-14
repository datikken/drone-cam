#include "TestHarness.h"

void registerSettingsTests(TestRegistry &r);
void registerFileUtilsTests(TestRegistry &r);

int main()
{
    TestRegistry r;
    registerSettingsTests(r);
    registerFileUtilsTests(r);
    return r.run();
}
