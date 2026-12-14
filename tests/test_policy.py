"""The policy checker must pass the shipped policy and catch each way of weakening it."""
import pytest

from qnx.image.check_policy import POLICY, problems

TEXT = POLICY.read_text(encoding="utf-8")


def test_the_shipped_policy_holds_every_rule():
    assert problems(TEXT) == []


@pytest.mark.parametrize("line", [
    "allow ivi_t modem_t:channel connect;",
    "allow ivi_t ecall_t:channel connect;",
    "allow console_t ecall_t:channel connect;",
    "allow rcm_t gnss_t:channel connect;",
    "allow_attach ivi_t {\n    /dev/modem0\n};",
    "allow ivi_t self:ability {\n    priority:0-63\n};",
    "allow ivi_t self:ability {\n    channel_connect:ecall_t\n};",
    "allow console_t self:ability {\n    settypeid:ecall_t\n};",
    "allow ivi_t self:ability {\n    setuid:700\n};",
    "allow ivi_t self:ability {\n    setgid\n};",
])
def test_an_added_permission_is_caught(line):
    assert problems(TEXT + "\n" + line + "\n")


def test_a_watchdog_that_cannot_kill_is_caught():
    start = TEXT.index("allow ham_t self:ability {")
    block = TEXT[start:TEXT.index("};", start)]
    assert problems(TEXT.replace(block, block.replace("    signal\n", "")))
