/* Public build deliberately contains no personal RIC/alias table. */
static const char *poc_alias(uint32_t ric)
{
    (void)ric;return "Unknown capcode";
}
static const char *poc_agency(uint32_t ric)
{
    (void)ric;return "";
}
