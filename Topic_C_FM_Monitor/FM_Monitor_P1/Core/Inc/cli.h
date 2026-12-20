#ifndef CLI_H
#define CLI_H

/* Reset the line editor state. Call before the scheduler starts. */
void Cli_Init(void);

/* FreeRTOS task entry for the USART2 command console. */
void Cli_Task(void *argument);

#endif /* CLI_H */
