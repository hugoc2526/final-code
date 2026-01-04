#include <stdio.h> 
#include <stdlib.h>

#define MAC

#ifdef MAC
#include <unistd.h>
#else
#include <Windows.h>
#include "rs232.h"
#include <conio.h>
#endif

#include "serial.h"

#define bdrate 115200               /* 115200 baud */

// function prototypes
float heightinput(void);
float scalefactor(float height);
void readfontdata(char *filename);
void readtextfile(char *filename, char *buffer, int bufsize);
float charAdvance(char c, float scale);
void sendtoarduino(char *gcode);
void renderword(char *word, float scale, float lineSpacing);
void resetpen(void);


void SendCommands (char *buffer );





// x and y are coordinates relative to the pen origin
// 0 = pen up and 1 = pen down
typedef struct {
    int x;
    int y;
    int pen;
} Stroke;

// Each character contains:
// ascii - ASCII code of the character
// numStrokes - number of stroke commands
// strokes - array of stroke commands
typedef struct {
    int ascii;
    int numStrokes;
    Stroke strokes[100];
} Character;

// Global font table recording ASCII code
Character font[128];




// Loads the entire SingleStrokeFont.txt file
// Each character's stroke list is stored 

void readfontdata(char *filename) {
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        perror(filename);
        return;
    }

    int marker, ascii, n;
    while (fscanf(fp, "%d %d %d", &marker, &ascii, &n) == 3) {

        font[ascii].ascii = ascii;
        font[ascii].numStrokes = n;

        // Read all strokes for this character
        for (int i = 0; i < n; i++) {
            int x, y, p;
            if (fscanf(fp, "%d %d %d", &x, &y, &p) != 3) break;
            font[ascii].strokes[i].x = x;
            font[ascii].strokes[i].y = y;
            font[ascii].strokes[i].pen = p;
        }
    }

    fclose(fp);
}




// Asks the user for a height between 4 and 10 mm


float heightinput() {
    int h;
    int result;

    while (1) {
        printf("Enter text height (4 to 10 mm): ");

        result = scanf("%d", &h);

        if (result != 1) {
            printf("Invalid input. Please enter a number between 4 and 10.\n");

            int c;
            while ((c = getchar()) != '\n' && c != EOF);

            continue;
        }

        if (h >= 4 && h <= 10) {
            return (float)h;
        }

        printf("Height must be between 4 and 10 mm.\n");
    }
}





// Converts the chosen height into a scale factor.
// scale = height/18.

float scalefactor(float height) {
    return height / 18.0f;
}




// Reads the entire text file into a buffer
// robot draws the text on the file

void readtextfile(char *filename, char *buffer, int bufsize) {
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        perror(filename);
        buffer[0] = '\0';
        return;
    }

    size_t len = fread(buffer, 1, bufsize - 1, fp);
    buffer[len] = '\0';

    fclose(fp);
}




// Returns how far to move in X after drawing a character 
// Uses the final stroke's X value, as defined by the font file

float charAdvance(char c, float scale) {
     int ascii = (int)c; 
      if (font[ascii].numStrokes <= 0)
       return 0.0f; 

       int lastIndex = font[ascii].numStrokes - 1;
        int rawX = font[ascii].strokes[lastIndex].x; 
        return rawX * scale; }




void sendtoarduino(char *gcode) {
    SendCommands(gcode);
}




// Draws the text exactly as written in the file.
// this means that all of the character drawing, pen up and down, X offset, LF and CR is sorted

void renderword(char *word, float scale, float lineSpacing) {

    char buffer[100];
    float CurrentX = 0.0f;
    float CurrentY = 0.0f;

    for (int i = 0; word[i] != '\0'; i++) {

        char c = word[i];

        // Handle CR (reset X position)
        if (c == '\r') {
            CurrentX = 0.0f;
            continue;
        }

        // Handle LF (move down lineSpacing mm)
        if (c == '\n') {
            CurrentY -= lineSpacing;
            CurrentX = 0.0f;
            continue;
        }

        // WRAPPING LOGIC
        // If next character would exceed 100 mm, wrap to next line
        if (CurrentX + charAdvance(c, scale) > 100.0f) {

            CurrentY -= lineSpacing;
            CurrentX = 0.0f;

        }

        // Skip characters with no strokes
        if (font[(int)c].numStrokes <= 0) {
            CurrentX += charAdvance(c, scale);
            continue;
        }

        // Draw each stroke of the character
        for (int s = 0; s < font[(int)c].numStrokes; s++) {

            int rawX = font[(int)c].strokes[s].x;
            int rawY = font[(int)c].strokes[s].y;
            int pen  = font[(int)c].strokes[s].pen;

            float X = CurrentX + rawX * scale;
            float Y = CurrentY + rawY * scale;

            if (pen == 0) {
                sprintf(buffer, "S0\n");
                sendtoarduino(buffer);
                sprintf(buffer, "G0 X%.2f Y%.2f\n", X, Y);
                sendtoarduino(buffer);
            }
            else {
                sprintf(buffer, "S1000\n");
                sendtoarduino(buffer);
                sprintf(buffer, "G1 X%.2f Y%.2f\n", X, Y);
                sendtoarduino(buffer);
            }
        }

        // Move X to the start of the next character
        CurrentX += charAdvance(c, scale);
    }
}



// resetpen()
// Lifts the pen and returns the robot to (0,0)


void resetpen() {
    char buffer[50];
    sprintf(buffer, "S0\n");
    sendtoarduino(buffer);
    sprintf(buffer, "G0 X0 Y0\n");
    sendtoarduino(buffer);
}




// Main function to initialize the robot, load font data, read text file and draw the text

int main()
{
    char buffer[100];
 
    // If we cannot open the port then give up immediatly
    if ( CanRS232PortBeOpened() == -1 )
    {
        printf ("\nUnable to open the COM port (specified in serial.h) ");
        exit (0);
    }

    // Time to wake up the robot
    printf ("\nAbout to wake up the robot\n");

    sprintf (buffer, "\n");
    PrintBuffer (&buffer[0]);
    #ifdef MAC
    sleep(0.1);
    #else
    Sleep(100);
    #endif


    // wait  until we see a dollar ($)
    WaitForDollar();

    printf ("\nThe robot is now ready to draw\n");

    //These commands get the robot into 'ready to draw mode' and need to be sent before any writing commands
    sprintf (buffer, "G1 X0 Y0 F1000\n");
    SendCommands(buffer);
    sprintf (buffer, "M3\n");
    SendCommands(buffer);
    sprintf (buffer, "S0\n");
    SendCommands(buffer);

    // Load font data
    readfontdata("SingleStrokeFont.txt");

    // Get height and compute scale
    float height = heightinput();
    float scale = scalefactor(height); 

    // Compute scaled line spacing
    float lineSpacing = 5.0f * scale * 18.0f;

    // Read text file
    char textBuffer[256];
    readtextfile("test.txt", textBuffer, sizeof(textBuffer));
    printf("Text to draw: %s\n", textBuffer);

    // Draw text exactly as written 
    renderword(textBuffer, scale, lineSpacing);

    // Return to (0,0) with pen up
    resetpen();

    // End of sample g-code
    

    // Before we exit the program we need to close the COM port
    CloseRS232Port();
    printf("Com port now closed\n");

    return (0);
}


// Send the data to the robot

void SendCommands (char *buffer )
{
    PrintBuffer (&buffer[0]);
    WaitForReply();
    #ifdef MAC
    sleep(0.1);
    #else
    Sleep(100); 
    #endif
}