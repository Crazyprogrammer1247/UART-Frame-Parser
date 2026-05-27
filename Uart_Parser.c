#include <stdio.h>
#include <stdint.h>

#define SOF 0xAA
#define MAX_PAYLOAD 16

/* PARSER STATES */
typedef enum
{
    WAIT_FOR_SOF,
    RECEIVE_CMD,
    RECEIVE_LEN,
    RECEIVE_PAYLOAD,
    RECEIVE_CHECKSUM

} ParserState;


/* UART PARSER STRUCTURE */
typedef struct
{
    ParserState state;

    uint8_t cmd;
    uint8_t len;

    uint8_t payload[MAX_PAYLOAD];

    uint8_t checksum;

    uint8_t payload_index;

    uint8_t calculated_checksum;

    uint32_t last_timestamp;

    uint32_t timeout_ms;

} UARTParser;


/* RESET PARSER */
void parser_reset(UARTParser *parser)
{
    parser->state = WAIT_FOR_SOF;

    parser->cmd = 0;
    parser->len = 0;

    parser->checksum = 0;

    parser->payload_index = 0;

    parser->calculated_checksum = 0;
}


/* INITIALIZE PARSER */
void parser_init(UARTParser *parser, uint32_t timeout_ms)
{
    parser_reset(parser);

    parser->timeout_ms = timeout_ms;

    parser->last_timestamp = 0;
}


/* FEED SINGLE BYTE */
int parser_feed(UARTParser *parser,
                uint8_t byte,
                uint32_t timestamp)
{
    uint32_t diff;
    int i;

    /* TIMEOUT CHECK */

    if ((parser->timeout_ms > 0) &&
        (parser->state != WAIT_FOR_SOF))
    {
        diff = timestamp - parser->last_timestamp;

        if (diff > parser->timeout_ms)
        {
            printf("TIMEOUT (%lu ms gap > %lu ms)\n",
                   (unsigned long)diff,
                   (unsigned long)parser->timeout_ms);

            parser_reset(parser);

            return -2;
        }
    }

    parser->last_timestamp = timestamp;

    switch (parser->state)
    {

        case WAIT_FOR_SOF:

            if (byte == SOF)
            {
                parser->state = RECEIVE_CMD;
            }

            break;


        case RECEIVE_CMD:

            parser->cmd = byte;

            parser->calculated_checksum = byte;

            parser->state = RECEIVE_LEN;

            break;


        case RECEIVE_LEN:

            parser->len = byte;

            parser->calculated_checksum ^= byte;

            parser->payload_index = 0;

            /* PAYLOAD SIZE CHECK */

            if (parser->len > MAX_PAYLOAD)
            {
                printf("PAYLOAD TOO LARGE\n");

                parser_reset(parser);

                return -1;
            }

            if (parser->len == 0)
            {
                parser->state = RECEIVE_CHECKSUM;
            }
            else
            {
                parser->state = RECEIVE_PAYLOAD;
            }

            break;


        case RECEIVE_PAYLOAD:

            parser->payload[parser->payload_index] = byte;

            parser->payload_index++;

            parser->calculated_checksum ^= byte;

            if (parser->payload_index >= parser->len)
            {
                parser->state = RECEIVE_CHECKSUM;
            }

            break;


        case RECEIVE_CHECKSUM:

            parser->checksum = byte;

            if (parser->checksum ==
                parser->calculated_checksum)
            {
                printf("\nFRAME OK\n");

                printf("CMD = 0x%02X\n",
                       parser->cmd);

                printf("LEN = %d\n",
                       parser->len);

                printf("PAYLOAD = ");

                for (i = 0; i < parser->len; i++)
                {
                    printf("%02X ",
                           parser->payload[i]);
                }

                printf("\n");

                printf("CHECKSUM = 0x%02X\n\n",
                       parser->checksum);

                parser_reset(parser);

                return 1;
            }
            else
            {
                printf("\nCHECKSUM ERROR\n");

                printf("EXPECTED = 0x%02X\n",
                       parser->calculated_checksum);

                printf("RECEIVED = 0x%02X\n\n",
                       parser->checksum);

                parser_reset(parser);

                return -1;
            }

            break;
    }

    return 0;
}


/* FEED COMPLETE STREAM */
void feed_stream(UARTParser *parser,
                 uint8_t *bytes,
                 uint32_t *times,
                 int count)
{
    int i;
    int result;

    for (i = 0; i < count; i++)
    {
        printf("t=%lu ms  byte=0x%02X -> ",
               (unsigned long)times[i],
               bytes[i]);

        result = parser_feed(parser,
                             bytes[i],
                             times[i]);

        switch (result)
        {
            case 1:

                printf("VALID FRAME RECEIVED\n");

                break;


            case -1:

                printf("PARSER RESET\n");

                break;


            case -2:

                printf("TIMEOUT RESET\n");

                /*
                    RE-FEED CURRENT BYTE
                */

                result = parser_feed(parser,
                                     bytes[i],
                                     times[i]);

                if (result == 0)
                {
                    printf("BYTE RE-FED\n");
                }

                break;


            default:

                printf("RECEIVING...\n");

                break;
        }
    }
}


/* MAIN FUNCTION */
int main()
{
    UARTParser parser;

    parser_init(&parser, 50);

    /*
        TEST 1
        VALID FRAME
    */

    printf("\n========== TEST 1 ==========\n\n");

    {
        uint8_t bytes1[] =
        {
            0xAA,
            0x01,
            0x03,
            0x10,
            0x20,
            0x30,
            0x022
        };

        uint32_t times1[] =
        {
            0,
            5,
            10,
            15,
            20,
            25,
            30
        };

        feed_stream(&parser,
                    bytes1,
                    times1,
                    7);
    }


    /*
        TEST 2
        TIMEOUT RECOVERY
    */

    printf("\n========== TEST 2 ==========\n\n");

    {
        uint8_t bytes2[] =
        {
            0xAA,
            0x01,
            0x03,
            0x10,

            0xAA,
            0x05,
            0x01,
            0x7F,
            0x7B
        };

        uint32_t times2[] =
        {
            0,
            5,
            10,
            15,

            200,
            205,
            210,
            215,
            220
        };

        feed_stream(&parser,
                    bytes2,
                    times2,
                    9);
    }

    return 0;
}
