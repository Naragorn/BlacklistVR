// Checks how the interface's blend rules are changed for its layer (render/LayerBlend.h).

#include <cstdio>

#include "render/LayerBlend.h"

namespace {

using namespace blvr;
using namespace blvr::render;

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

BlendRule Rule(bool enable, int source, int destination, int sourceAlpha, int destinationAlpha, UInt8 mask) {
	BlendRule rule;
	rule.enable = enable;
	rule.source = source;
	rule.destination = destination;
	rule.sourceAlpha = sourceAlpha;
	rule.destinationAlpha = destinationAlpha;
	rule.writeMask = mask;
	return rule;
}

void TestRules() {
	std::printf("The interface's blend rules for its layer\n");
	// Laid over what is there, colours only, as a frame nobody reads the alpha of allows.
	BlendRule found = Rule(true, kBlendSrcAlpha, kBlendInvSrcAlpha, kBlendZero, kBlendOne, 0x07);
	BlendRule rule = ForLayer(found);
	Check(rule.enable && rule.source == kBlendSrcAlpha && rule.destination == kBlendInvSrcAlpha && rule.operation == kBlendOpAdd,
	      "laid over what is there: its colours stay as they are");
	Check(rule.sourceAlpha == kBlendOne && rule.destinationAlpha == kBlendInvSrcAlpha && rule.operationAlpha == kBlendOpAdd,
	      "its alpha becomes source + there * (1 - source): the cover of both");
	Check(rule.writeMask == 0x0F, "and is written");
	Check(!Same(rule, found), "a changed rule is another rule");

	found = Rule(true, kBlendOne, kBlendInvSrcAlpha, kBlendOne, kBlendInvSrcAlpha, 0x0F);
	Check(Same(ForLayer(found), found), "a rule that is right already: unchanged");

	found = Rule(true, kBlendSrcAlpha, kBlendOne, kBlendSrcAlpha, kBlendOne, 0x0F);
	rule = ForLayer(found);
	Check(rule.source == kBlendSrcAlpha && rule.destination == kBlendOne, "light added to what is there: colours as they are");
	Check(rule.sourceAlpha == kBlendZero && rule.destinationAlpha == kBlendOne, "the cover stays what it was: light covers nothing");

	found = Rule(true, kBlendSrcAlpha, kBlendZero, kBlendZero, kBlendOne, 0x07);
	rule = ForLayer(found);
	Check(rule.sourceAlpha == kBlendOne && rule.destinationAlpha == kBlendZero && rule.writeMask == 0x0F,
	      "what is there replaced: the alpha is the source's");

	found = Rule(false, kBlendOne, kBlendZero, kBlendOne, kBlendZero, 0x07);
	rule = ForLayer(found);
	Check(!rule.enable && rule.writeMask == 0x0F && rule.sourceAlpha == kBlendOne && rule.destinationAlpha == kBlendZero,
	      "no blending, colours only: the alpha is written too, as the shader gives it");
	found = Rule(false, kBlendOne, kBlendZero, kBlendOne, kBlendZero, 0x0F);
	Check(Same(ForLayer(found), found), "no blending, everything written (the default): unchanged");

	found = Rule(true, kBlendSrcAlpha, kBlendInvSrcAlpha, kBlendZero, kBlendOne, 0x00);
	Check(Same(ForLayer(found), found), "a rule that writes no colour (a mask into the stencil): left alone");
	found = Rule(true, kBlendSrcAlpha, kBlendInvSrcAlpha, kBlendZero, kBlendOne, 0x08);
	Check(Same(ForLayer(found), found), "one that writes alpha alone: left alone too");
	found = Rule(true, kBlendSrcAlpha, kBlendInvSrcAlpha, kBlendZero, kBlendOne, 0x01);
	rule = ForLayer(found);
	Check(rule.writeMask == 0x09 && rule.sourceAlpha == kBlendOne, "one that writes red alone: red and alpha");
	found = Rule(true, kBlendSrcAlpha, kBlendInvSrcAlpha, kBlendOne, kBlendInvSrcAlpha, 0x0F);
	found.operationAlpha = 3;  // D3D11_BLEND_OP_REV_SUBTRACT
	Check(ForLayer(found).operationAlpha == kBlendOpAdd, "an alpha that was subtracted is added");
}

}  // namespace

int main() {
	TestRules();
	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
