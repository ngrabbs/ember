package com.example.ember;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.TimeUnit;
import org.junit.jupiter.api.BeforeAll;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.CsvSource;
import org.yamcs.cmdhistory.CommandHistoryPublisher;
import org.yamcs.commanding.PreparedCommand;
import org.yamcs.protobuf.Commanding.CommandId;
import org.yamcs.utils.TimeEncoding;

class EmberResultsTest {
    private static final int PING = 1, ACCEPTED = 0, COMPLETED = 2;
    private final History history = new History();
    private long now;
    private final EmberResults results = new EmberResults(() -> now);

    @BeforeAll
    static void initializeYamcsTime() {
        TimeEncoding.setUp();
    }

    // EmberResults receives already validated packets. Populate the fields it reads.
    private static ByteBuffer packet(int message, int transaction) {
        return ByteBuffer.allocate(WireProfile.MAX_PACKET)
            .putShort(WireProfile.MESSAGE_ID, (short) message)
            .putInt(WireProfile.TRANSACTION_EPOCH, 7)
            .putInt(WireProfile.TRANSACTION_ID, transaction);
    }

    private void register(int command) {
        results.register(CommandId.getDefaultInstance(), history, packet(command, 42).array());
    }

    private void reply(int transaction, int boot, int stage) {
        results.observe(packet(49, transaction) // COMMAND_RESPONSE
            .put(WireProfile.KIND, (byte) 2)
            .put(WireProfile.SOURCE, (byte) 2)
            .putInt(WireProfile.SOURCE_BOOT_ID, boot)
            .putShort(WireProfile.COMMAND_RESPONSE_COMMAND_ID, (short) PING)
            .put(WireProfile.COMMAND_RESPONSE_STAGE, (byte) stage).array());
    }

    private void advance(long milliseconds) {
        now += TimeUnit.MILLISECONDS.toNanos(milliseconds);
        results.expire();
    }

    @Test
    void pingCompletesBeyondTheOldFiveSecondDeadline() {
        reply(41, 3, COMPLETED); // Establish the current IHU boot.
        register(PING);
        advance(5913);
        reply(42, 3, COMPLETED);
        advance(10000);
        assertEquals(List.of("COMPLETED"), history.outcomes);
        assertEquals(List.of("PENDING", "OK"), history.completion);
    }

    @ParameterizedTest
    @CsvSource({"1, 10000", "2, 5000", "10, 5000", "11, 40000", "14, 40000",
                "1024, 40000", "1028, 40000"})
    void initialDeadlineExpiresOnce(int command, int deadlineMs) {
        register(command);
        advance(deadlineMs - 1);
        assertTrue(history.outcomes.isEmpty());
        advance(1);
        assertEquals(List.of("UNKNOWN"), history.outcomes);
        if (command == PING) reply(42, 3, COMPLETED);
        advance(40000);
        assertEquals(List.of("PENDING", "TIMEOUT"), history.completion);
        assertEquals(List.of("UNKNOWN"), history.outcomes);
    }

    @Test
    void onlyFirstMatchingAcceptanceStartsANewTenSecondWindow() {
        register(PING);
        advance(2000);
        reply(41, 3, ACCEPTED); // Different transaction.
        advance(4000);
        reply(42, 3, ACCEPTED);
        advance(3000);
        reply(42, 3, ACCEPTED);
        advance(6999);
        assertTrue(history.outcomes.isEmpty());
        advance(1);
        assertEquals(List.of("PENDING", "OK"), history.acceptance);
        assertEquals(List.of("PENDING", "TIMEOUT"), history.completion);
        assertEquals(List.of("UNKNOWN"), history.outcomes);
    }

    @Test
    void matchingReplyFromChangedBootLeavesPingUnknown() {
        reply(41, 3, COMPLETED);
        register(PING);
        reply(42, 4, COMPLETED);
        assertEquals(List.of("UNKNOWN"), history.outcomes);
        assertEquals(List.of("PENDING", "TIMEOUT"), history.completion);
        assertTrue(history.message.contains("boot identity changed"));
    }

    // Exercise Yamcs's default publishAck implementation and record its history columns.
    private static final class History implements CommandHistoryPublisher {
        final List<String> outcomes = new ArrayList<>();
        final List<String> acceptance = new ArrayList<>();
        final List<String> completion = new ArrayList<>();
        String message = "";

        @Override public void publish(CommandId id, String key, String value) {
            switch (key) {
                case "ember-outcome" -> outcomes.add(value);
                case "Acknowledge_EMBER_Acceptance_Status" -> acceptance.add(value);
                case CommandComplete_KEY + SUFFIX_STATUS -> completion.add(value);
                case CommandComplete_KEY + SUFFIX_MESSAGE -> message = value;
            }
        }
        @Override public void publish(CommandId id, String key, int value) {}
        @Override public void publish(CommandId id, String key, long value) {}
        @Override public void publish(CommandId id, String key, byte[] value) {}
        @Override public void addCommand(PreparedCommand command) {
            throw new AssertionError("Unexpected command submission");
        }
    }
}
